package android.view.inputmethod;
import android.view.KeyEvent;
import android.view.View;
public class BaseInputConnection implements InputConnection {
    public BaseInputConnection(View targetView, boolean fullEditor) {}
    public boolean commitText(CharSequence text, int newCursorPosition) { return false; }
    public boolean setComposingText(CharSequence text, int newCursorPosition) { return false; }
    public boolean finishComposingText() { return false; }
    public boolean deleteSurroundingText(int beforeLength, int afterLength) { return false; }
    public boolean deleteSurroundingTextInCodePoints(int beforeLength, int afterLength) { return false; }
    public boolean sendKeyEvent(KeyEvent event) { return false; }
    public boolean performEditorAction(int actionCode) { return false; }
}
