package android.media.audiopolicy;

public class AudioMix {
    public static final int MIX_STATE_MIXING = 1;
    public native int getMixState();
    public native String getRegistration();
}
