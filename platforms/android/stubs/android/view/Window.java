package android.view;
public abstract class Window {
    public static final int FEATURE_NO_TITLE = 1;
    public void setFlags(int flags, int mask) {}
    public View getDecorView() { return null; }
    public WindowManager.LayoutParams getAttributes() { return null; }
    public void setAttributes(WindowManager.LayoutParams a) {}
}
