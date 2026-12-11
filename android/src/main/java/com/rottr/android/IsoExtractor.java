package com.rottr.android;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.charset.Charset;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Set;

/**
 * XDVDFS (Xbox 360 disc image) extractor for ISO boot.
 *
 * The ShiftGlue SDK has no ISO mounting; it boots from an extracted folder
 * containing default.xex. Like an emulator, the launcher accepts an .iso,
 * extracts the game partition once to /storage/emulated/0/ROTTR/extracted,
 * and boots from there. A marker file records the source ISO identity
 * (path + size + mtime) so repeat launches skip extraction; an interrupted
 * extraction has no marker and is redone.
 *
 * Format verified against XenDroid/Xenia vfs/gdfx_util.h and
 * disc_image_device.cc: sector size 2048, volume descriptor at
 * game_offset + 32 sectors with magic "MICROSOFT*XBOX*MEDIA" (20 bytes),
 * root directory sector (LE u32 at +20) and size (LE u32 at +24).
 * Directory entries form a binary search tree addressed by ordinal
 * (byte offset = ordinal * 4): node_l/node_r (LE u16), sector (LE u32),
 * length (LE u32), attributes (0x10 = directory), name length, then the
 * Windows-1252 name. Entries never span sectors; 0xFF padding stands in
 * for the entry starting the next sector.
 */
final class IsoExtractor {
    static final String EXTRACTED_DIR = "/storage/emulated/0/ROTTR/extracted";
    private static final String MARKER = ".iso_source";
    private static final int SECTOR = 2048;
    private static final byte[] MAGIC = "MICROSOFT*XBOX*MEDIA".getBytes(Charset.forName("US-ASCII"));
    private static final long[] LIKELY_OFFSETS = {
            0x00000000L, 0x0000FB20L, 0x00020600L, 0x02080000L, 0x0FD90000L};
    private static final int ATTR_DIRECTORY = 0x10;
    private static final int MAX_DEPTH = 32;
    private static final int MAX_ENTRIES = 100000;

    interface Progress {
        void onProgress(long doneBytes, long totalBytes, String currentFile);
    }

    private static final class Entry {
        final String path;      // relative, '/'-separated
        final long offset;      // absolute byte offset in the ISO
        final long length;
        final boolean directory;

        Entry(String path, long offset, long length, boolean directory) {
            this.path = path;
            this.offset = offset;
            this.length = length;
            this.directory = directory;
        }
    }

    private IsoExtractor() {}

    /** True if the file has an XDVDFS volume descriptor at a known offset. */
    static boolean isIso(File f) {
        if (f == null || !f.isFile() || !f.canRead()) return false;
        try (RandomAccessFile raf = new RandomAccessFile(f, "r")) {
            return findPartition(raf) != null;
        } catch (IOException e) {
            return false;
        }
    }

    /** True if EXTRACTED_DIR already holds this exact ISO's contents. */
    static boolean isExtracted(File iso) {
        File dir = new File(EXTRACTED_DIR);
        if (!new File(dir, "default.xex").isFile()) return false;
        File marker = new File(dir, MARKER);
        if (!marker.isFile()) return false;
        try {
            byte[] buf = new byte[(int) Math.min(marker.length(), 4096)];
            try (RandomAccessFile raf = new RandomAccessFile(marker, "r")) {
                raf.readFully(buf);
            }
            return new String(buf, "UTF-8").trim().equals(identity(iso));
        } catch (IOException e) {
            return false;
        }
    }

    private static String identity(File iso) {
        return iso.getAbsolutePath() + "\n" + iso.length() + "\n" + iso.lastModified();
    }

    /** Returns {gameOffset, rootSector, rootSize} or null. */
    private static long[] findPartition(RandomAccessFile raf) throws IOException {
        long size = raf.length();
        byte[] header = new byte[28];
        for (long offset : LIKELY_OFFSETS) {
            long sector32 = offset + 32L * SECTOR;
            if (sector32 + header.length > size) continue;
            raf.seek(sector32);
            raf.readFully(header);
            boolean magic = true;
            for (int i = 0; i < MAGIC.length; i++) {
                if (header[i] != MAGIC[i]) { magic = false; break; }
            }
            if (!magic) continue;
            long rootSector = le32(header, 20);
            long rootSize = le32(header, 24);
            if (rootSize < 13 || rootSize > 32L * 1024 * 1024) continue;
            return new long[] {offset, rootSector, rootSize};
        }
        return null;
    }

    /**
     * Extracts the whole game partition to EXTRACTED_DIR.
     * Throws IOException with a user-readable message on failure.
     */
    static void extract(File iso, Progress progress) throws IOException {
        try (RandomAccessFile raf = new RandomAccessFile(iso, "r")) {
            long[] partition = findPartition(raf);
            if (partition == null) {
                throw new IOException("Not an Xbox 360 disc image (no XDVDFS partition): "
                        + iso.getName());
            }
            long gameOffset = partition[0];
            List<Entry> entries = new ArrayList<>();
            readDirectory(raf, gameOffset, partition[1], partition[2], "", 0, entries);
            boolean hasXex = false;
            long total = 0;
            for (Entry e : entries) {
                if (!e.directory) total += e.length;
                if (e.path.equalsIgnoreCase("default.xex")) hasXex = true;
            }
            if (!hasXex) {
                throw new IOException("ISO has no default.xex in its root directory");
            }
            File dir = new File(EXTRACTED_DIR);
            if (!dir.isDirectory() && !dir.mkdirs()) {
                throw new IOException("Cannot create " + EXTRACTED_DIR
                        + " (allow All files access)");
            }
            // Marker last: an interrupted run re-extracts next launch.
            new File(dir, MARKER).delete();
            byte[] buf = new byte[1024 * 1024];
            long done = 0;
            for (Entry e : entries) {
                String rel = e.path.equalsIgnoreCase("default.xex") ? "default.xex" : e.path;
                File out = new File(dir, rel);
                if (e.directory) {
                    out.mkdirs();
                    continue;
                }
                File parent = out.getParentFile();
                if (parent != null) parent.mkdirs();
                if (progress != null) progress.onProgress(done, total, rel);
                raf.seek(e.offset);
                long remaining = e.length;
                try (FileOutputStream fos = new FileOutputStream(out)) {
                    while (remaining > 0) {
                        int n = raf.read(buf, 0, (int) Math.min(buf.length, remaining));
                        if (n < 0) throw new IOException("ISO truncated reading " + rel);
                        fos.write(buf, 0, n);
                        remaining -= n;
                        done += n;
                        if (progress != null) progress.onProgress(done, total, rel);
                    }
                }
            }
            try (FileOutputStream fos = new FileOutputStream(new File(dir, MARKER))) {
                fos.write(identity(iso).getBytes("UTF-8"));
            }
        }
    }

    private static void readDirectory(RandomAccessFile raf, long gameOffset, long sector,
                                      long length, String prefix, int depth,
                                      List<Entry> out) throws IOException {
        if (depth > MAX_DEPTH) throw new IOException("ISO directory tree too deep");
        long tableSize = ((length + SECTOR - 1) / SECTOR) * SECTOR;
        if (tableSize > 64L * 1024 * 1024) throw new IOException("ISO directory table too large");
        byte[] table = new byte[(int) tableSize];
        raf.seek(gameOffset + sector * SECTOR);
        raf.readFully(table);
        walk(raf, gameOffset, table, 0, prefix, depth, out, new HashSet<>());
    }

    private static void walk(RandomAccessFile raf, long gameOffset, byte[] table, int ordinal,
                             String prefix, int depth, List<Entry> out,
                             Set<Integer> visited) throws IOException {
        if (out.size() > MAX_ENTRIES) throw new IOException("ISO has too many files");
        int off = ordinal * 4;
        if (off + 2 > table.length) return;
        if (!visited.add(ordinal)) return;  // cycle guard
        if (le16(table, off) == 0xFFFF) {
            // Padding: next entry starts at the next sector boundary.
            if (off % SECTOR == 0) return;
            int padded = ((off / SECTOR + 1) * SECTOR) / 4;
            walk(raf, gameOffset, table, padded, prefix, depth, out, visited);
            return;
        }
        if (off + 14 > table.length) return;
        int nodeL = le16(table, off);
        int nodeR = le16(table, off + 2);
        long sector = le32(table, off + 4);
        long length = le32(table, off + 8);
        int attributes = table[off + 12] & 0xFF;
        int nameLength = table[off + 13] & 0xFF;
        if (off + 14 + nameLength > table.length) return;
        String name = new String(table, off + 14, nameLength, Charset.forName("windows-1252"));
        if (name.isEmpty() || name.contains("/") || name.contains("\\")
                || name.equals(".") || name.equals("..")) {
            throw new IOException("ISO contains an invalid file name: " + name);
        }
        if (nodeL != 0) walk(raf, gameOffset, table, nodeL, prefix, depth, out, visited);
        String path = prefix.isEmpty() ? name : prefix + "/" + name;
        boolean directory = (attributes & ATTR_DIRECTORY) != 0;
        out.add(new Entry(path, gameOffset + sector * SECTOR, length, directory));
        if (directory && length > 0) {
            readDirectory(raf, gameOffset, sector, length, path, depth + 1, out);
        }
        if (nodeR != 0) walk(raf, gameOffset, table, nodeR, prefix, depth, out, visited);
    }

    private static int le16(byte[] b, int off) {
        return (b[off] & 0xFF) | ((b[off + 1] & 0xFF) << 8);
    }

    private static long le32(byte[] b, int off) {
        return (b[off] & 0xFFL) | ((b[off + 1] & 0xFFL) << 8)
                | ((b[off + 2] & 0xFFL) << 16) | ((b[off + 3] & 0xFFL) << 24);
    }
}
