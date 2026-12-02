package android.view;
import android.content.Context;
import android.os.IBinder;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
public class View {
    public interface OnTouchListener {
        boolean onTouch(View v, MotionEvent event);
    }
    public interface OnGenericMotionListener {
        boolean onGenericMotion(View v, MotionEvent event);
    }
    public interface OnKeyListener {
        boolean onKey(View v, int keyCode, KeyEvent event);
    }
    public View(Context context) {}
    public final Context getContext() { return null; }
    public void setFocusable(boolean focusable) {}
    public void setFocusableInTouchMode(boolean focusableInTouchMode) {}
    public void setOnTouchListener(OnTouchListener l) {}
    public void setOnGenericMotionListener(OnGenericMotionListener l) {}
    public void setOnKeyListener(OnKeyListener l) {}
    public void setPointerIcon(PointerIcon pointerIcon) {}
    public PointerIcon onResolvePointerIcon(MotionEvent event, int pointerIndex) { return null; }
    public final boolean requestFocus() { return true; }
    public void setSystemUiVisibility(int visibility) {}
    public final int getWidth() { return 0; }
    public final int getHeight() { return 0; }
    public IBinder getWindowToken() { return null; }
    public boolean onCheckIsTextEditor() { return false; }
    public InputConnection onCreateInputConnection(EditorInfo outAttrs) { return null; }
}
