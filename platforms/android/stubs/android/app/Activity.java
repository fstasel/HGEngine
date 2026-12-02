package android.app;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.View;
import android.view.Window;
public class Activity extends Context {
    public static final int RESULT_OK = -1;
    protected void onCreate(Bundle savedInstanceState) {}
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {}
    public void startActivityForResult(Intent intent, int requestCode) {}
    public void onWindowFocusChanged(boolean hasFocus) {}
    public final boolean requestWindowFeature(int featureId) { return false; }
    public Window getWindow() { return null; }
    public void setContentView(View view) {}
    public void finish() {}
    public final void runOnUiThread(Runnable action) {}
    public boolean dispatchKeyEvent(KeyEvent event) { return false; }
}
