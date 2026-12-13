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

import android.util.Log;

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
    static final String LOG_PATH = "/storage/emulated/0/ROTTR/rottr_iso_log.txt";
    // APK/device marker: ISO_BOOT_V2 loud probe + resume.
    static final String VERSION = "ISO_BOOT_V2";
    private static final String MARKER = ".iso_source";
    private static final String IN_PROGRESS = ".iso_inprogress";
    private static final int SECTOR = 2048;
    private static final byte[] MAGIC = "MICROSOFT*XBOX*MEDIA".getBytes(Charset.forName("US-ASCII"));
    private static final long[] LIKELY_OFFSETS = {
            0x00000000L, 0x0000FB20L, 0x00020600L, 0x02080000L, 0x0FD90000L, 0x18300000L};
    private static final int ATTR_DIRECTORY = 0x10;
    private static final int MAX_DEPTH = 32;
    private static final int MAX_ENTRIES = 100000;
    private static final int MAX_TREE_DEPTH = 256;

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

    /** Append one ISO_BOOT_V2 line to logcat and ROTTR/rottr_iso_log.txt. */
    static synchronized void log(String msg) {
        Log.i("ROTTR_ISO", VERSION + " " + msg);
        try {
            File f = new File(LOG_PATH);
            File parent = f.getParentFile();
            if (parent != null) parent.mkdirs();
            try (FileOutputStream o = new FileOutputStream(f, true)) {
                o.write((VERSION + " " + msg + "\n").getBytes("UTF-8"));
            }
        } catch (Throwable ignored) {}
    }

    static final class Probe {
        final boolean valid;
        final String detail;
        final long gameOffset, rootSector, rootSize;
        Probe(boolean v, String d, long g, long rs, long rz) {
            valid = v; detail = d; gameOffset = g; rootSector = rs; rootSize = rz;
        }
    }

    private static String printable(byte[] b, int n) {
        StringBuilder sb = new StringBuilder();
        for (int i = 0; i < n && i < b.length; i++) {
            int c = b[i] & 0xFF;
            sb.append(c >= 32 && c < 127 ? (char) c : '.');
        }
        return sb.toString();
    }

    /** Probe every known XDVDFS offset; detail always names what was found. */
    static Probe probe(File f) {
        if (f == null) return new Probe(false, "no file", 0, 0, 0);
        if (!f.isFile()) return new Probe(false, f.getAbsolutePath() + " is not a file", 0, 0, 0);
        if (!f.canRead()) return new Probe(false, f.getAbsolutePath()
                + " is not readable (grant All files access)", 0, 0, 0);
        try (RandomAccessFile raf = new RandomAccessFile(f, "r")) {
            return findPartition(raf, f);
        } catch (Throwable e) {
            return new Probe(false, "cannot read " + f.getAbsolutePath() + ": " + e, 0, 0, 0);
        }
    }

    static boolean isIso(File f) { return probe(f).valid; }

    static boolean hasExtractedMarker() {
        File dir = new File(EXTRACTED_DIR);
        return new File(dir, "default.xex").isFile() && new File(dir, MARKER).isFile();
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

    private static Probe findPartition(RandomAccessFile raf, File f) throws IOException {
        long size = raf.length();
        StringBuilder diag = new StringBuilder();
        diag.append(f.getAbsolutePath()).append(" size=").append(size);
        byte[] header = new byte[28];
        for (long offset : LIKELY_OFFSETS) {
            long sector32 = offset + 32L * SECTOR;
            diag.append("\n  probe 0x").append(Long.toHexString(offset)).append(": ");
            if (sector32 + header.length > size) { diag.append("beyond EOF"); continue; }
            raf.seek(sector32);
            raf.readFully(header);
            boolean magic = true;
            for (int i = 0; i < MAGIC.length; i++) {
                if (header[i] != MAGIC[i]) { magic = false; break; }
            }
            if (!magic) { diag.append("magic='").append(printable(header, 20)).append("'"); continue; }
            long rootSector = le32(header, 20);
            long rootSize = le32(header, 24);
            long rootOff = offset + rootSector * SECTOR;
            diag.append("XDVDFS rootSector=").append(rootSector).append(" rootSize=").append(rootSize);
            if (rootSize < 13 || rootSize > 32L * 1024 * 1024) { diag.append(" REJECTED bad root size"); continue; }
            if (rootOff < 0 || rootOff + rootSize > size) { diag.append(" REJECTED root beyond EOF"); continue; }
            return new Probe(true, diag.toString(), offset, rootSector, rootSize);
        }
        diag.append("\nNot a raw Xbox 360 XDVDFS ISO (GOD/CSO/zip/truncated images are not supported).");
        return new Probe(false, diag.toString(), 0, 0, 0);
    }

    /**
     * Extracts the whole game partition to EXTRACTED_DIR.
     * Throws IOException with a user-readable message on failure.
     */
    static void extract(File iso, Progress progress) throws IOException {
        try (RandomAccessFile raf = new RandomAccessFile(iso, "r")) {
            Probe partition = findPartition(raf, iso);
            log("extract probe: " + partition.detail);
            if (!partition.valid) throw new IOException(partition.detail);
            long gameOffset = partition.gameOffset;
            List<Entry> entries = new ArrayList<>();
            readDirectory(raf, gameOffset, partition.rootSector, partition.rootSize,
                    "", 0, entries, true);
            Entry xex = null;
            long total = 0;
            for (Entry e : entries) {
                if (!e.directory) {
                    total += e.length;
                    if (e.offset < 0 || e.offset + e.length > raf.length()) {
                        throw new IOException("ISO truncated: " + e.path + " needs bytes "
                                + e.offset + ".." + (e.offset + e.length)
                                + " but image is " + raf.length());
                    }
                }
                if (!e.directory && e.path.equalsIgnoreCase("default.xex")) xex = e;
            }
            if (xex == null) throw new IOException("ISO has no default.xex file in its root directory");
            byte[] xexMagic = new byte[4];
            raf.seek(xex.offset);
            raf.readFully(xexMagic);
            if (!"XEX2".equals(new String(xexMagic, "US-ASCII"))) {
                throw new IOException("default.xex in ISO is not an XEX2 executable (magic='"
                        + printable(xexMagic, 4) + "')");
            }
            File dir = new File(EXTRACTED_DIR);
            if (!dir.isDirectory() && !dir.mkdirs()) {
                throw new IOException("Cannot create " + EXTRACTED_DIR + " (allow All files access)");
            }
            // Resume only our own interrupted run of this exact ISO: the
            // in-progress identity must match, files land via .iso-part and
            // are renamed only when complete, so a same-size final file in a
            // resumed run is a completed file. Nothing in ROTTR/ is wiped.
            boolean resume = false;
            File inProgress = new File(dir, IN_PROGRESS);
            try {
                if (inProgress.isFile()) {
                    byte[] b = new byte[(int) Math.min(inProgress.length(), 4096)];
                    try (RandomAccessFile m = new RandomAccessFile(inProgress, "r")) { m.readFully(b); }
                    resume = new String(b, "UTF-8").trim().equals(identity(iso));
                }
            } catch (IOException ignored) {}
            long needed = 0;
            for (Entry e : entries) {
                if (e.directory) continue;
                String rel = e.path.equalsIgnoreCase("default.xex") ? "default.xex" : e.path;
                File out = new File(dir, rel);
                if (!(resume && out.isFile() && out.length() == e.length)) needed += e.length;
            }
            long usable = dir.getUsableSpace();
            log("entries=" + entries.size() + " total=" + total + " needed=" + needed
                    + " usable=" + usable + " resume=" + resume
                    + " partition=0x" + Long.toHexString(gameOffset));
            if (usable > 0 && needed > usable) {
                throw new IOException("Not enough free space: extraction needs "
                        + (needed / (1024 * 1024)) + " MB, only "
                        + (usable / (1024 * 1024)) + " MB free");
            }
            new File(dir, MARKER).delete();
            try (FileOutputStream o = new FileOutputStream(inProgress)) {
                o.write(identity(iso).getBytes("UTF-8"));
            }
            byte[] buf = new byte[1024 * 1024];
            long done = 0;
            for (Entry e : entries) {
                String rel = e.path.equalsIgnoreCase("default.xex") ? "default.xex" : e.path;
                File out = new File(dir, rel);
                if (e.directory) { out.mkdirs(); continue; }
                if (resume && out.isFile() && out.length() == e.length) {
                    done += e.length;
                    if (progress != null) progress.onProgress(done, total, rel + " (already done)");
                    continue;
                }
                File parent = out.getParentFile();
                if (parent != null && !parent.isDirectory() && !parent.mkdirs()) {
                    throw new IOException("Cannot create folder " + parent);
                }
                if (progress != null) progress.onProgress(done, total, rel);
                File part = new File(out.getAbsolutePath() + ".iso-part");
                part.delete();
                raf.seek(e.offset);
                long remaining = e.length;
                try (FileOutputStream fos = new FileOutputStream(part)) {
                    while (remaining > 0) {
                        int n = raf.read(buf, 0, (int) Math.min(buf.length, remaining));
                        if (n < 0) throw new IOException("ISO truncated reading " + rel);
                        fos.write(buf, 0, n);
                        remaining -= n;
                        done += n;
                        if (progress != null) progress.onProgress(done, total, rel);
                    }
                }
                if (part.length() != e.length) {
                    throw new IOException("Short write for " + rel + ": " + part.length()
                            + " of " + e.length + " bytes");
                }
                if (out.exists() && !out.delete()) throw new IOException("Cannot replace " + rel);
                if (!part.renameTo(out)) throw new IOException("Cannot finish " + rel);
            }
            try (FileOutputStream fos = new FileOutputStream(new File(dir, MARKER))) {
                fos.write(identity(iso).getBytes("UTF-8"));
            }
            inProgress.delete();
            log("extraction complete: " + EXTRACTED_DIR + " bytes=" + total);
        }
    }

    private static void readDirectory(RandomAccessFile raf, long gameOffset, long sector,
                                      long length, String prefix, int depth,
                                      List<Entry> out, boolean root) throws IOException {
        if (depth > MAX_DEPTH) throw new IOException("ISO directory tree too deep");
        // Xenia: root table at exact size, subdirectories rounded up to a
        // sector and clamped to the image (trimmed final sector).
        long tableSize = root ? length : ((length + SECTOR - 1) / SECTOR) * SECTOR;
        if (tableSize > 64L * 1024 * 1024) throw new IOException("ISO directory table too large");
        long off = gameOffset + sector * SECTOR;
        if (off < 0 || off >= raf.length()) {
            throw new IOException("ISO directory at " + off + " beyond EOF " + raf.length());
        }
        tableSize = Math.min(tableSize, raf.length() - off);
        byte[] table = new byte[(int) tableSize];
        raf.seek(off);
        raf.readFully(table);
        walk(raf, gameOffset, table, 0, prefix, depth, 0, out, new HashSet<>());
    }

    private static void walk(RandomAccessFile raf, long gameOffset, byte[] table, int ordinal,
                             String prefix, int depth, int treeDepth, List<Entry> out,
                             Set<Integer> visited) throws IOException {
        if (out.size() > MAX_ENTRIES) throw new IOException("ISO has too many files");
        if (treeDepth > MAX_TREE_DEPTH) throw new IOException("ISO directory search tree too deep");
        int off = ordinal * 4;
        if (off + 2 > table.length) {
            throw new IOException("ISO directory entry " + ordinal + " out of bounds ("
                    + prefix + ")");
        }
        if (!visited.add(ordinal)) throw new IOException("ISO directory tree cycle (" + prefix + ")");
        if (le16(table, off) == 0xFFFF) {
            // Padding: next entry starts at the next sector boundary.
            if (off % SECTOR == 0) return;
            int padded = ((off / SECTOR + 1) * SECTOR) / 4;
            walk(raf, gameOffset, table, padded, prefix, depth, treeDepth + 1, out, visited);
            return;
        }
        if (off + 14 > table.length) throw new IOException("ISO directory header out of bounds (" + prefix + ")");
        int nodeL = le16(table, off);
        int nodeR = le16(table, off + 2);
        long sector = le32(table, off + 4);
        long length = le32(table, off + 8);
        int attributes = table[off + 12] & 0xFF;
        int nameLength = table[off + 13] & 0xFF;
        if (off + 14 + nameLength > table.length) throw new IOException("ISO directory name out of bounds (" + prefix + ")");
        String name = new String(table, off + 14, nameLength, Charset.forName("windows-1252"));
        if (name.isEmpty() || name.contains("/") || name.contains("\\")
                || name.equals(".") || name.equals("..")) {
            throw new IOException("ISO contains an invalid file name: " + name);
        }
        if (nodeL != 0) walk(raf, gameOffset, table, nodeL, prefix, depth, treeDepth + 1, out, visited);
        String path = prefix.isEmpty() ? name : prefix + "/" + name;
        boolean directory = (attributes & ATTR_DIRECTORY) != 0;
        out.add(new Entry(path, gameOffset + sector * SECTOR, length, directory));
        if (directory && length > 0) {
            readDirectory(raf, gameOffset, sector, length, path, depth + 1, out, false);
        }
        if (nodeR != 0) walk(raf, gameOffset, table, nodeR, prefix, depth, treeDepth + 1, out, visited);
    }

    private static int le16(byte[] b, int off) {
        return (b[off] & 0xFF) | ((b[off + 1] & 0xFF) << 8);
    }

    private static long le32(byte[] b, int off) {
        return (b[off] & 0xFFL) | ((b[off + 1] & 0xFFL) << 8)
                | ((b[off + 2] & 0xFFL) << 16) | ((b[off + 3] & 0xFFL) << 24);
    }
}
