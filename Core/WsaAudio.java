import android.content.Context;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioPlaybackConfiguration;
import android.media.AudioRecord;
import android.os.Looper;
import java.util.HashSet;
import java.util.Set;
import java.io.FileOutputStream;
import java.io.FileDescriptor;
import android.app.ActivityManager;
import android.os.Handler;
import android.os.SystemClock;
import android.content.pm.ApplicationInfo;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.nio.charset.StandardCharsets;

public final class WsaAudio {
    private static Context context() throws Exception {
        Looper.prepareMainLooper();
        Class<?> thread = Class.forName("android.app.ActivityThread");
        var constructor = thread.getDeclaredConstructor();
        constructor.setAccessible(true);
        Context system = (Context)thread.getMethod("getSystemContext").invoke(constructor.newInstance());
        Class<?> services = Class.forName("android.media.MediaServiceManager");
        Class.forName("android.media.MediaFrameworkPlatformInitializer")
            .getMethod("setMediaServiceManager", services).invoke(null, services.getConstructor().newInstance());
        return system.createPackageContext("com.android.shell", 0);
    }

    private static String icon(android.content.pm.ApplicationInfo app, android.content.pm.PackageManager packages) {
        try {
            var drawable = app.loadIcon(packages);
            var bitmap = android.graphics.Bitmap.createBitmap(64, 64, android.graphics.Bitmap.Config.ARGB_8888);
            drawable.setBounds(0, 0, 64, 64);
            drawable.draw(new android.graphics.Canvas(bitmap));
            var png = new java.io.ByteArrayOutputStream();
            if (bitmap.compress(android.graphics.Bitmap.CompressFormat.PNG, 100, png))
                return android.util.Base64.encodeToString(png.toByteArray(), android.util.Base64.NO_WRAP);
        } catch (RuntimeException unavailable) {
            return "";
        }
        return "";
    }

    private final Context shell;
    private final AudioManager manager;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final WsaPool pool = new WsaPool();
    private final Set<Integer> systemUids = new HashSet<>();
    private final Map<Integer, Route> routes = new HashMap<>();
    private final FileOutputStream output = new FileOutputStream(FileDescriptor.out);
    private final java.lang.reflect.Method uidMethod = AudioPlaybackConfiguration.class.getMethod("getClientUid");
    private final java.lang.reflect.Method activeMethod = AudioPlaybackConfiguration.class.getMethod("isActive");
    private final Runnable refresh = this::rebalance;
    private int capacity = WsaPool.LIMIT;

    private WsaAudio(Context context) throws Exception {
        shell = context;
        manager = shell.getSystemService(AudioManager.class);
    }

    private synchronized void send(String header, byte[] samples) {
        try {
            output.write((header + "\n").getBytes(StandardCharsets.UTF_8));
            if (samples != null) output.write(samples);
        } catch (java.io.IOException disconnected) {
            System.exit(0);
        }
    }

    private void playback(List<AudioPlaybackConfiguration> players) {
        Set<Integer> prepared = new HashSet<>();
        Set<Integer> active = new HashSet<>();
        try {
            for (var player : players) {
                int uid = (int)uidMethod.invoke(player);
                if (uid % 100000 < 10000 || systemUids.contains(uid)) continue;
                prepared.add(uid);
                if ((boolean)activeMethod.invoke(player)) active.add(uid);
            }
        } catch (ReflectiveOperationException error) {
            throw new IllegalStateException(error);
        }
        pool.playback(prepared, active, SystemClock.elapsedRealtime());
        rebalance();
    }

    private final class Route {
        final WsaPool.App app;
        final Object policy;
        final AudioRecord record;
        final String description;
        final Runnable pause = this::pause;
        boolean transmitting;
        boolean closed;

        Route(WsaPool.App item) throws Exception {
            app = item;
            var packages = shell.getPackageManager();
            String[] names = packages.getPackagesForUid(app.uid);
            if (names == null || names.length == 0) throw new IllegalStateException("Missing package");
            var info = packages.getApplicationInfo(names[0], 0);
            String label = info.loadLabel(packages).toString().replaceAll("\\p{Cntrl}", " ").trim();
            description = "+" + app.uid + " " + icon(info, packages) + " " + (label.isEmpty() ? names[0] : label);
            Object mix = buildMix(app.uid);
            policy = register(mix);
            AudioRecord sink = null;
            try {
                sink = (AudioRecord)policyClass("AudioPolicy").getMethod("createAudioRecordSink", policyClass("AudioMix"))
                    .invoke(policy, mix);
                sink.startRecording();
                if (sink.getRecordingState() != AudioRecord.RECORDSTATE_RECORDING)
                    throw new IllegalStateException("Submix unavailable");
                record = sink;
            } catch (Exception error) {
                if (sink != null) sink.release();
                unregister(policy);
                throw error;
            }
            app.resident = true;
            new Thread(this::capture, "vmex-" + app.uid).start();
        }

        synchronized void update() {
            if (app.active) {
                handler.removeCallbacks(pause);
                if (!transmitting) {
                    send(description, null);
                    transmitting = true;
                    notifyAll();
                }
            } else if (transmitting && !handler.hasCallbacks(pause)) handler.postDelayed(pause, 180);
        }

        synchronized void pause() {
            if (transmitting) send("-" + app.uid, null);
            transmitting = false;
        }

        synchronized void close() {
            handler.removeCallbacks(pause);
            pause();
            closed = true;
            app.resident = false;
            notifyAll();
            record.stop();
            record.release();
            unregister(policy);
        }

        void capture() {
            byte[] data = new byte[1920];
            String header = "=" + app.uid;
            try {
                for (;;) {
                    synchronized (this) {
                        while (!closed && !transmitting) wait();
                        if (closed) return;
                    }
                    int offset = 0;
                    while (offset < data.length) {
                        int count = record.read(data, offset, data.length - offset);
                        if (count <= 0) return;
                        offset += count;
                    }
                    synchronized (this) {
                        if (transmitting) send(header, data);
                    }
                }
            } catch (InterruptedException interrupted) {
                Thread.currentThread().interrupt();
            } finally {
                handler.post(() -> {
                    if (routes.remove(app.uid, this)) {
                        close();
                        app.retryAt = SystemClock.elapsedRealtime() + 5000;
                        rebalance();
                    }
                });
            }
        }
    }

    private void rebalance() {
        handler.removeCallbacks(refresh);
        long now = SystemClock.elapsedRealtime();
        var desired = pool.select(now, capacity);
        for (var route : new java.util.ArrayList<>(routes.values())) {
            if (!desired.contains(route.app)) {
                routes.remove(route.app.uid);
                route.close();
            }
        }
        for (var item : desired) {
            Route route = routes.get(item.uid);
            if (route == null) {
                try {
                    route = new Route(item);
                    routes.put(item.uid, route);
                } catch (CapacityException full) {
                    capacity = routes.size();
                    handler.postDelayed(this::retryCapacity, 30000);
                    handler.post(refresh);
                    return;
                } catch (Exception unavailable) {
                    item.retryAt = now + 30000;
                    send("!" + item.uid, null);
                    handler.post(refresh);
                    return;
                }
            }
            route.update();
        }
        long next = Long.MAX_VALUE;
        for (var app : pool.apps.values()) {
            if (app.retryAt > now) next = Math.min(next, app.retryAt);
            if (!app.active && app.stopped + WsaPool.HOLD > now) next = Math.min(next, app.stopped + WsaPool.HOLD);
        }
        if (next != Long.MAX_VALUE) handler.postDelayed(refresh, next - now);
    }

    private void retryCapacity() {
        capacity = WsaPool.LIMIT;
        rebalance();
    }

    private void packages() {
        systemUids.clear();
        for (var item : pool.apps.values()) item.installed = false;
        var packages = shell.getPackageManager();
        for (var app : packages.getInstalledApplications(0)) {
            if (app.uid % 100000 < 10000) continue;
            if ((app.flags & ApplicationInfo.FLAG_SYSTEM) == 0) pool.app(app.uid).installed = true;
            else if (packages.getLaunchIntentForPackage(app.packageName) == null) systemUids.add(app.uid);
        }
        for (var item : pool.apps.values())
            if (item.installed) systemUids.remove(item.uid);
    }

    private void watch() throws Exception {
        var activity = shell.getSystemService(ActivityManager.class);
        int foreground = ActivityManager.RunningAppProcessInfo.IMPORTANCE_FOREGROUND;
        packages();
        var changes = new android.content.IntentFilter();
        changes.addAction(android.content.Intent.ACTION_PACKAGE_ADDED);
        changes.addAction(android.content.Intent.ACTION_PACKAGE_REMOVED);
        changes.addDataScheme("package");
        shell.registerReceiver(new android.content.BroadcastReceiver() {
            @Override public void onReceive(Context context, android.content.Intent event) {
                if (android.content.Intent.ACTION_PACKAGE_REMOVED.equals(event.getAction())
                    && event.getBooleanExtra(android.content.Intent.EXTRA_REPLACING, false)) return;
                int uid = event.getIntExtra(android.content.Intent.EXTRA_UID, -1);
                Route old = routes.remove(uid);
                if (old != null) old.close();
                pool.apps.remove(uid);
                packages();
                playback(manager.getActivePlaybackConfigurations());
            }
        }, changes, null, handler, Context.RECEIVER_EXPORTED);
        Class<?> listener = Class.forName("android.app.ActivityManager$OnUidImportanceListener");
        Object observer = java.lang.reflect.Proxy.newProxyInstance(listener.getClassLoader(), new Class<?>[]{listener},
            (proxy, method, values) -> {
                switch (method.getName()) {
                    case "hashCode": return System.identityHashCode(proxy);
                    case "equals": return proxy == values[0];
                    case "toString": return "WsaForeground";
                    case "onUidImportance":
                        int uid = (int)values[0];
                        int importance = (int)values[1];
                        if (uid % 100000 >= 10000) handler.post(() -> {
                            if (systemUids.contains(uid)) return;
                            var item = pool.app(uid);
                            item.foreground = importance <= foreground;
                            if (item.foreground) item.recent = SystemClock.elapsedRealtime();
                            rebalance();
                        });
                }
                return null;
            });
        ActivityManager.class.getMethod("addOnUidImportanceListener", listener, int.class)
            .invoke(activity, observer, foreground);
        var processes = activity.getRunningAppProcesses();
        if (processes != null) for (var process : processes)
            if (process.uid % 100000 >= 10000 && !systemUids.contains(process.uid) && process.importance <= foreground)
                pool.app(process.uid).foreground = true;
        manager.registerAudioPlaybackCallback(new AudioManager.AudioPlaybackCallback() {
            @Override public void onPlaybackConfigChanged(List<AudioPlaybackConfiguration> players) {
                playback(players);
            }
        }, handler);
        playback(manager.getActivePlaybackConfigurations());
        send(".ready", null);
        Looper.loop();
    }

    private static Class<?> policyClass(String name) throws ClassNotFoundException {
        return Class.forName("android.media.audiopolicy." + name);
    }

    private static Object buildMix(int uid) throws Exception {
        Class<?> rule = policyClass("AudioMixingRule");
        Class<?> rules = policyClass("AudioMixingRule$Builder");
        Object filter = rules.getConstructor().newInstance();
        rules.getMethod("addMixRule", int.class, Object.class)
            .invoke(filter, rule.getField("RULE_MATCH_UID").getInt(null), uid);
        Class<?> mixes = policyClass("AudioMix$Builder");
        Object builder = mixes.getConstructor(rule).newInstance(rules.getMethod("build").invoke(filter));
        AudioFormat format = new AudioFormat.Builder().setSampleRate(48000)
            .setEncoding(AudioFormat.ENCODING_PCM_16BIT).setChannelMask(AudioFormat.CHANNEL_OUT_STEREO).build();
        mixes.getMethod("setFormat", AudioFormat.class).invoke(builder, format);
        mixes.getMethod("setRouteFlags", int.class).invoke(builder, policyClass("AudioMix").getField("ROUTE_FLAG_LOOP_BACK").getInt(null));
        return mixes.getMethod("build").invoke(builder);
    }

    private static final class CapacityException extends Exception {}

    private Object register(Object registered) throws Exception {
        Class<?> mix = policyClass("AudioMix");
        Class<?> policy = policyClass("AudioPolicy");
        Class<?> policies = policyClass("AudioPolicy$Builder");
        Object config = policies.getConstructor(Context.class).newInstance(shell);
        policies.getMethod("addMix", mix).invoke(config, registered);
        Object routing = policies.getMethod("build").invoke(config);
        if ((int)AudioManager.class.getMethod("registerAudioPolicy", policy).invoke(manager, routing) != 0)
            throw new CapacityException();
        return routing;
    }

    private void unregister(Object routing) {
        try {
            AudioManager.class.getMethod("unregisterAudioPolicy", policyClass("AudioPolicy")).invoke(manager, routing);
        } catch (ReflectiveOperationException error) {
            throw new IllegalStateException(error);
        }
    }

    public static void main(String[] args) throws Exception {
        String path = System.getenv("CLASSPATH");
        if (path != null && path.matches("/data/local/tmp/vmex\\.[A-Za-z0-9]{8}"))
            java.nio.file.Files.deleteIfExists(java.nio.file.Paths.get(path));
        new WsaAudio(context()).watch();
    }
}
