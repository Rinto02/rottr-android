package com.rottr.android;

import android.content.Context;
import android.content.SharedPreferences;
import android.os.StatFs;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.FileReader;
import java.io.IOException;
import java.util.ArrayList;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;

/**
 * PRIVATE_IMPORT_V1: one real copy of the player's own game into internal
 * app-private storage (filesDir, /data/data/...), like the PC port importer.
 *
 * Why: the shared copy lives under /storage/emulated/0, which Android serves
 * through FUSE, and the SDK memory-maps a disc image, so streaming reads can
 * page-fault through FUSE. Internal filesDir is the real filesystem. This is
 * not a symlink and not getExternalFilesDir (also FUSE).
 *
 * Saves and shader/pipeline caches were already private and are untouched:
 * app.root is filesDir, so saves are files/user and caches files/user/cache.
 * The original shared files are only read, never modified or deleted.
 */
final class GameImport {
    static final String SHARED = "/storage/emulated/0/ROTTR";
    private static final String MANIFEST = "game-import.txt";

    private GameImport() {}

    interface Progress {
        void update(String file, long done, long total, long bytesPerSecond);
    }

    static final class Installed {
        File root;
        String mode = "";
        String source = "";
        long bytes;
        int files;
    }

    static final class Result {
        final boolean ok;
        final String message;
        Result(boolean ok, String message) { this.ok = ok; this.message = message; }
    }

    static File privateDir(Context c) { return new File(c.getFilesDir(), "game"); }
    static File privateIso(Context c) { return new File(c.getFilesDir(), "game.iso"); }

    static boolean hasXex(File dir) {
        if (dir == null || !dir.isDirectory()) return false;
        if (new File(dir, "default.xex").isFile()) return true;
        File[] kids = dir.listFiles();
        if (kids != null) {
            for (File k : kids) {
                if (k.isFile() && k.getName().equalsIgnoreCase("default.xex")) return true;
            }
        }
        return false;
    }

    /** Validated private copy, or null. Quick check only: no gigabyte scan at start. */
    static Installed installed(Context c) {
        File manifest = new File(c.getFilesDir(), MANIFEST);
        if (!manifest.isFile()) return null;
        Installed in = new Installed();
        String root = "";
        try (BufferedReader r = new BufferedReader(new FileReader(manifest))) {
            String line;
            while ((line = r.readLine()) != null) {
                int eq = line.indexOf('=');
                if (eq < 0) continue;
                String k = line.substring(0, eq), v = line.substring(eq + 1);
                switch (k) {
                    case "mode": in.mode = v; break;
                    case "source": in.source = v; break;
                    case "root": root = v; break;
                    case "bytes": in.bytes = Long.parseLong(v); break;
                    case "files": in.files = Integer.parseInt(v); break;
                    default: break;
                }
            }
        } catch (Throwable t) {
            return null;
        }
        // Only ever boot the two known private locations, whatever the file says.
        if (in.mode.equals("extracted")) {
            in.root = privateDir(c);
            if (!hasXex(in.root)) return null;
        } else if (in.mode.equals("iso")) {
            in.root = privateIso(c);
            if (!in.root.isFile() || in.root.length() != in.bytes || in.bytes <= 0) return null;
        } else {
            return null;
        }
        if (!root.isEmpty() && !root.equals(in.root.getAbsolutePath())) return null;
        return in;
    }

    static boolean usingPrivate(Context c, SharedPreferences p) {
        return p.getBoolean("use_private_game", true) && installed(c) != null;
    }

    private static void addDir(Set<String> seen, List<File> out, File f) {
        if (f != null && seen.add(f.getAbsolutePath())) out.add(f);
    }

    /**
     * Extracted game folder the code can actually see: the folder the user
     * picked, ROTTR/extracted, the ISO's folder, then one level of subfolders.
     * A folder counts only with default.xex in it.
     */
    static File findExtracted(SharedPreferences p) {
        List<File> roots = new ArrayList<>();
        Set<String> seen = new LinkedHashSet<>();
        String picked = p.getString("extracted_path", "");
        if (!picked.isEmpty()) addDir(seen, roots, new File(picked));
        addDir(seen, roots, new File(SHARED, "extracted"));
        addDir(seen, roots, new File(SHARED, "game"));
        File iso = findIso(p);
        if (iso != null && iso.getParentFile() != null) {
            addDir(seen, roots, new File(iso.getParentFile(), "extracted"));
        }
        addDir(seen, roots, new File(SHARED));
        if (iso != null) addDir(seen, roots, iso.getParentFile());
        for (File r : roots) if (hasXex(r)) return r;
        for (File r : roots) {
            File[] kids = r.listFiles();
            if (kids == null) continue;
            for (File k : kids) if (k.isDirectory() && hasXex(k)) return k;
        }
        return null;
    }

    /** Same ISO the game boots today: picked path, rottr.iso, else first *.iso. */
    static File findIso(SharedPreferences p) {
        String picked = p.getString("iso_path", "");
        if (!picked.isEmpty() && new File(picked).isFile()) return new File(picked);
        File def = new File(SHARED, "rottr.iso");
        if (def.isFile()) return def;
        File[] kids = new File(SHARED).listFiles();
        if (kids != null) {
            for (File k : kids) {
                if (k.isFile() && k.getName().toLowerCase(Locale.ROOT).endsWith(".iso")) return k;
            }
        }
        return null;
    }

    static String gb(long bytes) {
        return String.format(Locale.US, "%.2f GB", bytes / 1e9);
    }

    // ---- the copy ----

    private final Context ctx;
    private final Progress progress;
    private volatile boolean cancelled;
    private long done, copied, total, t0, lastUi;
    private final byte[] buf = new byte[2 << 20];

    GameImport(Context ctx, Progress progress) {
        this.ctx = ctx.getApplicationContext();
        this.progress = progress;
    }

    void cancel() { cancelled = true; }

    private void tick(String file, boolean force) {
        long now = System.nanoTime();
        if (!force && now - lastUi < 200_000_000L) return;
        lastUi = now;
        long bps = t0 > 0 && now > t0 ? copied * 1_000_000_000L / (now - t0) : 0;
        progress.update(file, done, total, bps);
    }

    private static long freeBytes(File dir) {
        try {
            dir.mkdirs();
            return new StatFs(dir.getAbsolutePath()).getAvailableBytes();
        } catch (Throwable t) {
            return 0;
        }
    }

    private static boolean skipped(String rel) {
        String l = rel.toLowerCase(Locale.ROOT);
        // Never drag the shared ISO, logs or caches into an extracted copy.
        return l.endsWith(".iso") || l.endsWith(".part")
                || l.equals("rottr_log.txt") || l.equals("rottr_crash_log.txt")
                || l.equals("rottr_iso_log.txt")
                || l.startsWith("shader-cache/") || l.startsWith(".git/");
    }

    private static final class Item {
        File src;
        String rel;
        long size;
    }

    private void scan(File dir, String prefix, List<Item> out) throws IOException {
        File[] kids = dir.listFiles();
        if (kids == null) throw new IOException("Cannot read folder: " + dir);
        for (File k : kids) {
            String rel = prefix + k.getName();
            if (k.isDirectory()) {
                if (!skipped(rel + "/")) scan(k, rel + "/", out);
            } else if (k.isFile() && !skipped(rel)) {
                Item i = new Item();
                i.src = k;
                i.rel = rel;
                i.size = k.length();
                out.add(i);
            }
        }
    }

    /** Bytes still to write: complete files are skipped, a .part resumes. */
    private static long remaining(File dest, long size) {
        if (dest.isFile() && dest.length() == size) return 0;
        File part = new File(dest.getPath() + ".part");
        long have = part.isFile() && part.length() <= size ? part.length() : 0;
        return size - have;
    }

    private void copyOne(File src, File dest, String label) throws IOException {
        long size = src.length();
        if (dest.isFile() && dest.length() == size) {
            done += size;
            tick(label, false);
            return;
        }
        File parent = dest.getParentFile();
        if (parent != null) parent.mkdirs();
        File part = new File(dest.getPath() + ".part");
        long have = part.isFile() && part.length() <= size ? part.length() : 0;
        if (have == 0 && part.exists()) part.delete();
        done += have;
        tick(label, true);
        try (FileInputStream in = new FileInputStream(src);
             FileOutputStream out = new FileOutputStream(part, have > 0)) {
            if (have > 0) in.getChannel().position(have);
            int n;
            while ((n = in.read(buf)) > 0) {
                if (cancelled) throw new IOException("cancelled");
                out.write(buf, 0, n);
                done += n;
                copied += n;
                tick(label, false);
            }
            out.flush();
            out.getFD().sync();
        }
        if (part.length() != size) {
            throw new IOException(label + ": copied " + part.length() + " of " + size + " bytes");
        }
        if (dest.exists() && !dest.delete()) throw new IOException("Cannot replace " + dest);
        if (!part.renameTo(dest)) throw new IOException("Cannot finish " + dest);
        tick(label, true);
    }

    private void writeManifest(String mode, File source, File root, long bytes, int files)
            throws IOException {
        File tmp = new File(ctx.getFilesDir(), MANIFEST + ".part");
        try (FileOutputStream o = new FileOutputStream(tmp)) {
            o.write(("mode=" + mode + "\nsource=" + source.getAbsolutePath()
                    + "\nroot=" + root.getAbsolutePath() + "\nbytes=" + bytes
                    + "\nfiles=" + files + "\n").getBytes("UTF-8"));
            o.getFD().sync();
        }
        File dest = new File(ctx.getFilesDir(), MANIFEST);
        if (dest.exists() && !dest.delete()) throw new IOException("Cannot write import manifest");
        if (!tmp.renameTo(dest)) throw new IOException("Cannot finish import manifest");
    }

    private Result checkSpace(long need, File destDir) {
        long free = freeBytes(destDir);
        if (need > free - (512L << 20)) {
            return new Result(false, "Not enough internal space: need " + gb(need)
                    + " more, free " + gb(free) + ". Free space and tap import again; "
                    + "finished files are kept.");
        }
        return null;
    }

    Result importExtracted(File src) {
        try {
            if (!hasXex(src)) {
                return new Result(false, "No default.xex in " + src
                        + ". Pick the extracted game folder itself.");
            }
            progress.update("Scanning " + src + " ...", 0, 0, 0);
            List<Item> items = new ArrayList<>();
            scan(src, "", items);
            File dest = privateDir(ctx);
            total = 0;
            long need = 0;
            for (Item i : items) {
                total += i.size;
                need += remaining(new File(dest, i.rel), i.size);
            }
            Result space = checkSpace(need, dest);
            if (space != null) return space;
            done = 0;
            t0 = System.nanoTime();
            for (Item i : items) {
                if (cancelled) return cancelledResult();
                copyOne(i.src, new File(dest, i.rel), i.rel);
            }
            for (Item i : items) {
                File f = new File(dest, i.rel);
                if (!f.isFile() || f.length() != i.size) {
                    return new Result(false, "Import check failed on " + i.rel
                            + ". Tap import again; finished files are kept.");
                }
            }
            if (!hasXex(dest)) return new Result(false, "Import check failed: no default.xex");
            writeManifest("extracted", src, dest, total, items.size());
            return new Result(true, "Imported " + items.size() + " files, " + gb(total)
                    + " to private storage. The game now boots from the private copy.");
        } catch (IOException e) {
            return "cancelled".equals(e.getMessage()) ? cancelledResult()
                    : new Result(false, "Import failed: " + e.getMessage()
                            + " Tap import again; finished files are kept.");
        } catch (Throwable t) {
            return new Result(false, "Import failed: " + t);
        }
    }

    /**
     * No extracted folder: copy the ISO itself private. The SDK disc mount is
     * the device-proven path, so this tests FUSE without a new unproven
     * XDVDFS extractor. An extracted import later replaces it.
     */
    Result importIso(File src) {
        try {
            File dest = privateIso(ctx);
            total = src.length();
            if (total <= 0) return new Result(false, "ISO is empty or unreadable: " + src);
            Result space = checkSpace(remaining(dest, total), ctx.getFilesDir());
            if (space != null) return space;
            done = 0;
            t0 = System.nanoTime();
            copyOne(src, dest, src.getName());
            if (!dest.isFile() || dest.length() != total) {
                return new Result(false, "Import check failed on the ISO copy. Tap import again.");
            }
            writeManifest("iso", src, dest, total, 1);
            return new Result(true, "Imported ISO, " + gb(total)
                    + " to private storage. The game now boots from the private copy.");
        } catch (IOException e) {
            return "cancelled".equals(e.getMessage()) ? cancelledResult()
                    : new Result(false, "Import failed: " + e.getMessage()
                            + " Tap import again; the partial copy resumes.");
        } catch (Throwable t) {
            return new Result(false, "Import failed: " + t);
        }
    }

    private Result cancelledResult() {
        return new Result(false, "Import cancelled. Finished files are kept; "
                + "tap import again to resume. The shared game still boots.");
    }
}
