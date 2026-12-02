package android.view;
import android.os.Vibrator;
public final class InputDevice {
    public static InputDevice getDevice(int id) { return null; }
    public static int[] getDeviceIds() { return null; }
    public Vibrator getVibrator() { return null; }
    public boolean isVirtual() { return false; }
    public int getKeyboardType() { return 0; }
    public int getSources() { return 0; }
}
