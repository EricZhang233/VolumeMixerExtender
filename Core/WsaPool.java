import java.util.ArrayList;
import java.util.Comparator;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

final class WsaPool {
    static final int LIMIT = 10;
    static final long HOLD = 60000;

    static final class App {
        final int uid;
        boolean active;
        boolean prepared;
        boolean foreground;
        boolean resident;
        boolean mixing;
        boolean installed;
        long recent;
        long stopped = -HOLD;
        long retryAt;

        App(int uid) { this.uid = uid; }

        int priority(long now) {
            if (foreground) return 7;
            if (mixing) return 6;
            if (active) return resident ? 6 : 5;
            if (prepared && stopped < 0) return 4;
            if (now - stopped < HOLD) return 2;
            if (prepared || stopped >= 0) return 1;
            return 0;
        }
    }

    final Map<Integer, App> apps = new HashMap<>();

    App app(int uid) { return apps.computeIfAbsent(uid, App::new); }

    void playback(Set<Integer> prepared, Set<Integer> playing, long now) {
        for (int uid : prepared) app(uid);
        for (App item : apps.values()) {
            boolean live = playing.contains(item.uid);
            boolean ready = prepared.contains(item.uid);
            if (item.active && !live) item.stopped = now;
            if (ready && !item.prepared) item.stopped = -HOLD;
            if (live != item.active || ready != item.prepared) item.recent = now;
            item.active = live;
            item.prepared = ready;
        }
    }

    List<App> select(long now, int capacity) {
        List<App> ranked = new ArrayList<>();
        for (App item : apps.values()) {
            if (item.retryAt > now) continue;
            if (item.priority(now) > 0 || item.installed) ranked.add(item);
        }
        ranked.sort(Comparator.<App>comparingInt(a -> a.priority(now))
            .thenComparingLong(a -> a.recent)
            .thenComparing(a -> a.resident)
            .reversed().thenComparingInt(a -> a.uid));
        return ranked.subList(0, Math.min(capacity, ranked.size()));
    }
}
