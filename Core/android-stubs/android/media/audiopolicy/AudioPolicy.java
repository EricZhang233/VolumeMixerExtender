package android.media.audiopolicy;

public class AudioPolicy {
    public static abstract class AudioPolicyStatusListener {
        public void onMixStateUpdate(AudioMix mix) {}
    }
}
