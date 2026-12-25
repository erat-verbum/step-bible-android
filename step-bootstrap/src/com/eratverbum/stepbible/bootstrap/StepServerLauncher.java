package com.eratverbum.stepbible.bootstrap;

import com.tyndalehouse.step.server.STEPTomcatServer;
import java.lang.reflect.Method;
import java.lang.reflect.Field;
import java.io.PrintStream;
import java.io.FileOutputStream;
import java.io.File;
import java.nio.file.Files;
import java.text.SimpleDateFormat;
import java.util.Date;
import java.util.Locale;

public class StepServerLauncher {
    private static final String DEFAULT_WAR_PATH = "step-web";
    private static final String DEFAULT_PORT = "8989";

    private static PrintStream diag;

    private static String ts() {
        return new SimpleDateFormat("HH:mm:ss.SSS", Locale.US).format(new Date());
    }

    private static void log(String msg) {
        if (diag != null) {
            diag.println("[" + ts() + "] " + msg);
            diag.flush();
        }
    }

    public static void main(String[] args) {
        String home = System.getProperty("user.home",
            "/data/data/com.eratverbum.stepbible/files");
        try {
            String diagPath = home + "/step-jvm-crash.log";
            try {
                diag = new PrintStream(new FileOutputStream(diagPath, true), true);
            } catch (Exception ignored) {}
            try {
                System.setOut(new PrintStream(new FileOutputStream(home + "/step-stdout.log", false), true));
                System.setErr(new PrintStream(new FileOutputStream(home + "/step-stderr.log", false), true));
            } catch (Exception ignored) {}

            Runtime.getRuntime().addShutdownHook(new Thread() {
                @Override public void run() {
                    log("=== JVM SHUTDOWN HOOK FIRED ===");
                }
            });

            Thread.setDefaultUncaughtExceptionHandler(new Thread.UncaughtExceptionHandler() {
                @Override public void uncaughtException(Thread t, Throwable e) {
                    if (diag != null) {
                        log("=== UNCAUGHT EXCEPTION in thread '" + t.getName() + "' ===");
                        e.printStackTrace(diag);
                    }
                }
            });

            log("=== StepServerLauncher.main() started ===");
            log("user.home=" + home);
            log("java.io.tmpdir=" + System.getProperty("java.io.tmpdir"));

            String tmpdir = System.getProperty("java.io.tmpdir");
            if (tmpdir != null) {
                new File(tmpdir).mkdirs();
                log("tmpdir created: " + tmpdir);
            }

            log("Creating STEPTomcatServer...");
            STEPTomcatServer server = new STEPTomcatServer(true);
            log("STEPTomcatServer created");

            java.util.ResourceBundle emptyBundle = new java.util.PropertyResourceBundle(
                new java.io.StringReader(""));
            Field[] fields = STEPTomcatServer.class.getDeclaredFields();
            for (Field f : fields) {
                if (f.getType().equals(java.util.ResourceBundle.class)) {
                    f.setAccessible(true);
                    f.set(server, emptyBundle);
                }
            }

            log("Linking jsword data...");
            linkJswordData(home);
            log("jsword data linked");

            Runtime rt = Runtime.getRuntime();
            log("Memory before start(): free=" + (rt.freeMemory()/1024/1024) + "MB total=" + (rt.totalMemory()/1024/1024) + "MB max=" + (rt.maxMemory()/1024/1024) + "MB");

            Method start = STEPTomcatServer.class.getDeclaredMethod("start");
            start.setAccessible(true);
            log("Calling start()...");
            start.invoke(server);
            log("Server started successfully!");

            log("Entering await loop...");
            new java.util.concurrent.CountDownLatch(1).await();

        } catch (Throwable e) {
            if (diag != null) {
                log("=== FATAL EXCEPTION ===");
                log("type: " + e.getClass().getName());
                log("message: " + e.getMessage());
                e.printStackTrace(diag);
                diag.flush();
            }
            try {
                FileOutputStream fos = new FileOutputStream(home + "/step_crash.log");
                PrintStream ps = new PrintStream(fos, true);
                e.printStackTrace(ps);
                ps.close();
            } catch (Exception ignored) {}
            throw new RuntimeException("STEP server startup failed", e);
        }
    }

    private static void linkJswordData(String home) {
        try {
            File jswordHome = new File(home, ".jsword");
            File jswordSource = new File(home, "step/homes/jsword");
            File swordSource = new File(home, "step/homes/sword");
            if (!jswordSource.exists()) return;
            jswordHome.mkdirs();

            linkDir(new File(jswordHome, "modules"), new File(swordSource, "modules"));

            File modsDest = new File(jswordHome, "mods.d");
            File modsSource = new File(swordSource, "mods.d");
            if (Files.exists(modsDest.toPath(), java.nio.file.LinkOption.NOFOLLOW_LINKS)) {
                deleteRecursive(modsDest);
            }
            if (modsSource.exists()) {
                modsDest.mkdirs();
                File[] confs = modsSource.listFiles((d, n) -> n.endsWith(".conf"));
                if (confs != null) {
                    for (File conf : confs) {
                        File dest = new File(modsDest, conf.getName());
                        Files.copy(conf.toPath(), dest.toPath(),
                            java.nio.file.StandardCopyOption.REPLACE_EXISTING);
                    }
                }
                System.err.println("Copied mods.d to jsword");
            }

            linkDir(new File(jswordHome, "lucene/Sword"), new File(jswordSource, "lucene/Sword"));
            linkDir(new File(jswordHome, "step"), new File(jswordSource, "step"));

        } catch (Exception e) {
            System.err.println("Failed to link jsword data: " + e.getMessage());
        }
    }

    private static void copyRecursive(File src, File dst) throws Exception {
        if (src.isDirectory()) {
            dst.mkdirs();
            File[] children = src.listFiles();
            if (children != null) {
                for (File c : children) copyRecursive(c, new File(dst, c.getName()));
            }
        } else {
            dst.getParentFile().mkdirs();
            java.nio.file.Files.copy(src.toPath(), dst.toPath(),
                java.nio.file.StandardCopyOption.REPLACE_EXISTING);
        }
    }

    private static void linkDir(File link, File target) throws Exception {
        if (!target.exists()) {
            if (Files.exists(link.toPath(), java.nio.file.LinkOption.NOFOLLOW_LINKS)) {
                deleteRecursive(link);
            }
            return;
        }
        link.getParentFile().mkdirs();
        if (Files.exists(link.toPath(), java.nio.file.LinkOption.NOFOLLOW_LINKS)) {
            if (Files.isSymbolicLink(link.toPath())) {
                try {
                    java.nio.file.Path current = Files.readSymbolicLink(link.toPath());
                    if (current.equals(target.toPath().toAbsolutePath())) return;
                } catch (Exception ignored) {}
                Files.delete(link.toPath());
            } else {
                deleteRecursive(link);
            }
        }
        try {
            Files.createSymbolicLink(link.toPath(), target.toPath().toAbsolutePath());
        } catch (Exception e) {
            System.err.println("Symlink failed, copying: " + e.getMessage());
            if (Files.exists(link.toPath(), java.nio.file.LinkOption.NOFOLLOW_LINKS)) {
                deleteRecursive(link);
            }
            copyRecursive(target, link);
        }
    }

    private static void deleteRecursive(File f) throws Exception {
        if (Files.isSymbolicLink(f.toPath())) {
            Files.delete(f.toPath());
            return;
        }
        if (f.isDirectory()) {
            File[] children = f.listFiles();
            if (children != null) {
                for (File c : children) deleteRecursive(c);
            }
        }
        f.delete();
    }
}
