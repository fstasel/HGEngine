package org.libsdl.app;

import android.app.Activity;
import android.content.ClipData;
import android.content.ContentResolver;
import android.content.Context;
import android.content.Intent;
import android.content.res.Configuration;
import android.content.res.Resources;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.IBinder;
import android.os.VibrationEffect;
import android.os.Vibrator;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.PointerIcon;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.Window;
import android.view.WindowManager;
import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputMethodManager;
import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;

public class SDLActivity extends Activity implements SurfaceHolder.Callback, View.OnTouchListener, View.OnGenericMotionListener {
    private static boolean sLibLoaded = false;

    static {
        try {
            System.loadLibrary("main");
            sLibLoaded = true;
        } catch (Throwable t) {
        }
    }

    public static native int nativeInit(String dataDir);
    public static native void nativeSetSurface(Surface surface, int width, int height);
    public static native void nativeOnMouse(int kind, int sdlButton, float x, float y, float vw, float vh, int wheelY, int isMouse);
    public static native void nativeOnKey(int action, int keyCode, int repeatCount, int unicodeChar);
    public static native void nativeOnText(String text);
    public static native void nativeOnPadButton(int deviceId, int keyCode, int down);
    public static native void nativeOnPadAxes(int deviceId, float lx, float ly, float rx, float ry, float hx, float hy, float lt, float rt);
    public static native void nativeOnImportStaged(String dirPath);
    public static native void nativeOnImportProgress(int pct, String message);

    private static final int REQ_OPEN_DOCUMENT = 4101;
    private static final int REQ_OPEN_DOCUMENT_TREE = 4102;

    private SurfaceView mSurfaceView;
    private int mButtonsDown = 0;
    private static Thread sGameThread = null;
    private static Vibrator sDeviceVibrator = null;
    private static SDLActivity sInstance = null;
    private static volatile boolean sTextInputActive = false;

    public static void vibrateGamepad(int devId, int durationMs, int amplitude) {
        try {
            Vibrator target = null;
            if (devId > 0) {
                InputDevice dev = InputDevice.getDevice(devId);
                if (dev != null) {
                    Vibrator dv = dev.getVibrator();
                    if (dv != null && dv.hasVibrator()) target = dv;
                }
            }
            if (target == null) target = sDeviceVibrator;
            if (target == null || !target.hasVibrator()) return;
            if (durationMs <= 0 || amplitude <= 0) {
                target.cancel();
                return;
            }
            int amp = (amplitude > 255) ? 255 : amplitude;
            target.vibrate(VibrationEffect.createOneShot((long)durationMs, amp));
        } catch (Throwable t) {
        }
    }

    private boolean hasHardwareAlphabeticKeyboard() {
        try {
            Resources res = getResources();
            if (res != null) {
                Configuration cfg = res.getConfiguration();
                /* KEYBOARD_QWERTY = 2, HARDKEYBOARDHIDDEN_NO = 1 */
                if (cfg != null && cfg.keyboard == 2 && cfg.hardKeyboardHidden == 1) {
                    return true;
                }
            }
            int[] ids = InputDevice.getDeviceIds();
            if (ids != null) {
                for (int i = 0; i < ids.length; i++) {
                    InputDevice dev = InputDevice.getDevice(ids[i]);
                    /* KEYBOARD_TYPE_ALPHABETIC = 2, SOURCE_KEYBOARD = 0x101 */
                    if (dev != null && !dev.isVirtual() && dev.getKeyboardType() == 2 && (dev.getSources() & 0x101) == 0x101) {
                        return true;
                    }
                }
            }
        } catch (Throwable t) {
        }
        return false;
    }

    public static void setTextInputActive(final int active) {
        final SDLActivity act = sInstance;
        if (act == null) return;
        try {
            act.runOnUiThread(new Runnable() {
                @Override
                public void run() {
                    try {
                        if (act.mSurfaceView == null) return;
                        InputMethodManager imm = (InputMethodManager)act.getSystemService("input_method");
                        if (active != 0) {
                            /* Only bring up the on-screen soft keyboard when no physical alphabetic keyboard is connected */
                            if (act.hasHardwareAlphabeticKeyboard()) {
                                sTextInputActive = false;
                                return;
                            }
                            sTextInputActive = true;
                            act.mSurfaceView.setFocusable(true);
                            act.mSurfaceView.setFocusableInTouchMode(true);
                            act.mSurfaceView.requestFocus();
                            if (imm != null) {
                                imm.restartInput(act.mSurfaceView);
                                imm.showSoftInput(act.mSurfaceView, 0);
                            }
                        } else {
                            sTextInputActive = false;
                            if (imm != null) {
                                IBinder tok = act.mSurfaceView.getWindowToken();
                                if (tok != null) {
                                    imm.hideSoftInputFromWindow(tok, 0);
                                }
                                imm.restartInput(act.mSurfaceView);
                            }
                        }
                    } catch (Throwable t) {
                    }
                }
            });
        } catch (Throwable t) {
        }
    }

    public static void openDocumentPicker() {
        final SDLActivity act = sInstance;
        if (act == null) return;
        try {
            act.runOnUiThread(new Runnable() {
                @Override
                public void run() {
                    try {
                        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                        intent.addCategory(Intent.CATEGORY_OPENABLE);
                        intent.setType("*/*");
                        intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
                        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
                        act.startActivityForResult(intent, REQ_OPEN_DOCUMENT);
                    } catch (Throwable t) {
                    }
                }
            });
        } catch (Throwable t) {
        }
    }

    public static void openFolderPicker() {
        final SDLActivity act = sInstance;
        if (act == null) return;
        try {
            act.runOnUiThread(new Runnable() {
                @Override
                public void run() {
                    try {
                        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PREFIX_URI_PERMISSION);
                        act.startActivityForResult(intent, REQ_OPEN_DOCUMENT_TREE);
                    } catch (Throwable t) {
                    }
                }
            });
        } catch (Throwable t) {
        }
    }

    public static void clearStagingCache() {
        final SDLActivity act = sInstance;
        if (act == null) return;
        try {
            File cacheDir = act.getCacheDir();
            if (cacheDir != null) {
                deleteRecursive(new File(cacheDir, "import_staging"));
            }
        } catch (Throwable t) {
        }
    }

    private static String queryDisplayName(ContentResolver cr, Uri uri, int idx) {
        String name = null;
        Cursor cur = null;
        try {
            cur = cr.query(uri, new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null);
            if (cur != null && cur.moveToFirst()) {
                int col = cur.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (col >= 0) name = cur.getString(col);
            }
        } catch (Throwable t) {
        } finally {
            if (cur != null) {
                try { cur.close(); } catch (Throwable ignore) {}
            }
        }
        if (name == null || name.length() == 0) {
            String seg = uri.getLastPathSegment();
            if (seg != null && seg.length() > 0) {
                int slash = seg.lastIndexOf('/');
                name = (slash >= 0 && slash + 1 < seg.length()) ? seg.substring(slash + 1) : seg;
            }
        }
        if (name == null || name.length() == 0) {
            name = "import_" + idx + ".bin";
        }
        name = name.replace('/', '_').replace('\\', '_');
        if (".".equals(name) || "..".equals(name)) {
            name = "import_" + idx + ".bin";
        }
        return name;
    }

    private static void deleteRecursive(File f) {
        if (f == null || !f.exists()) return;
        File[] children = f.listFiles();
        if (children != null) {
            for (int i = 0; i < children.length; i++) {
                deleteRecursive(children[i]);
            }
        }
        try { f.delete(); } catch (Throwable ignore) {}
    }

    private static String sanitizeChildName(String name, String fallback) {
        if (name == null || name.length() == 0) return fallback;
        String clean = name.replace('/', '_').replace('\\', '_');
        if (".".equals(clean) || "..".equals(clean) || clean.length() == 0) return fallback;
        return clean;
    }

    private static long queryUriSize(ContentResolver cr, Uri uri) {
        if (cr == null || uri == null) return 0L;
        Cursor cur = null;
        try {
            cur = cr.query(uri, new String[] { OpenableColumns.SIZE }, null, null, null);
            if (cur != null && cur.moveToFirst()) {
                int col = cur.getColumnIndex(OpenableColumns.SIZE);
                if (col >= 0 && !cur.isNull(col)) {
                    long sz = cur.getLong(col);
                    if (sz > 0L) return sz;
                }
            }
        } catch (Throwable t) {
        } finally {
            if (cur != null) {
                try { cur.close(); } catch (Throwable ignore) {}
            }
        }
        return 0L;
    }

    private static int countTreeFiles(ContentResolver cr, Uri treeUri, String docId, int depth) {
        if (cr == null || treeUri == null || docId == null || depth > 6) return 0;
        int total = 0;
        Uri childrenUri = DocumentsContract.buildChildDocumentsUriUsingTree(treeUri, docId);
        Cursor cur = null;
        try {
            cur = cr.query(
                childrenUri,
                new String[] {
                    DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                    DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                    DocumentsContract.Document.COLUMN_MIME_TYPE
                },
                null, null, null
            );
            if (cur == null) return 0;
            while (cur.moveToNext()) {
                String childDocId = cur.getString(0);
                String rawName = cur.getString(1);
                String mime = cur.getString(2);
                if (childDocId == null) continue;
                String safeName = sanitizeChildName(rawName, "item");
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    if (safeName.startsWith(".")) continue;
                    total += countTreeFiles(cr, treeUri, childDocId, depth + 1);
                } else {
                    total++;
                }
            }
        } catch (Throwable t) {
        } finally {
            if (cur != null) {
                try { cur.close(); } catch (Throwable ignore) {}
            }
        }
        return total;
    }

    private static void copySingleUriToFile(ContentResolver cr, Uri uri, File outFile, String label,
                                            long[] byteState, int fileIdx, int totalFiles) {
        if (cr == null || uri == null || outFile == null) return;
        InputStream in = null;
        FileOutputStream out = null;
        try {
            File parent = outFile.getParentFile();
            if (parent != null && !parent.exists()) parent.mkdirs();
            long knownTotal = (byteState != null) ? byteState[1] : 0L;
            int initPct = (knownTotal > 0L)
                          ? (2 + (int)((byteState[0] * 33L) / knownTotal))
                          : (2 + ((fileIdx * 33) / (totalFiles > 0 ? totalFiles : 1)));
            if (initPct < 2) initPct = 2;
            if (initPct > 35) initPct = 35;
            if (sLibLoaded) {
                nativeOnImportProgress(initPct, "Staging: " + label);
            }
            in = cr.openInputStream(uri);
            if (in == null) return;
            out = new FileOutputStream(outFile);
            byte[] buf = new byte[65536];
            long fileCopied = 0L;
            int n;
            while ((n = in.read(buf)) > 0) {
                out.write(buf, 0, n);
                fileCopied += n;
                if (byteState != null) byteState[0] += n;
                long nowNs = System.nanoTime();
                if (sLibLoaded && (byteState == null || (nowNs - byteState[2]) >= 30000000L)) {
                    if (byteState != null) byteState[2] = nowNs;
                    long cumBytes = (byteState != null) ? byteState[0] : fileCopied;
                    int pct = (knownTotal > 0L)
                              ? (2 + (int)((cumBytes * 33L) / knownTotal))
                              : (2 + ((fileIdx * 33) / (totalFiles > 0 ? totalFiles : 1)));
                    if (pct < 2) pct = 2;
                    if (pct > 35) pct = 35;
                    String sizeStr = (fileCopied >= 1024L * 1024L)
                                     ? ((fileCopied / (1024L * 1024L)) + " MB")
                                     : (((fileCopied + 1023L) / 1024L) + " KB");
                    nativeOnImportProgress(pct, "Copying " + label + " (" + sizeStr + ")...");
                }
            }
        } catch (Throwable t) {
            if (sLibLoaded) {
                nativeOnImportProgress(0, "Failed reading selected file: " + label);
            }
        } finally {
            if (out != null) { try { out.close(); } catch (Throwable ignore) {} }
            if (in != null)  { try { in.close();  } catch (Throwable ignore) {} }
        }
    }

    private static void copyUriToDir(ContentResolver cr, Uri uri, File stageDir, int idx, int totalUris, long[] byteState) {
        if (cr == null || uri == null) return;
        String name = queryDisplayName(cr, uri, idx);
        copySingleUriToFile(cr, uri, new File(stageDir, name), name, byteState, idx, totalUris);
    }

    private static void copyTreeNodeToDir(ContentResolver cr, Uri treeUri, String docId, File dstDir,
                                          int depth, int[] fileCounter, int totalFiles, long[] byteState) {
        if (cr == null || treeUri == null || docId == null || dstDir == null || depth > 6) return;
        if (!dstDir.exists()) dstDir.mkdirs();
        Uri childrenUri = DocumentsContract.buildChildDocumentsUriUsingTree(treeUri, docId);
        Cursor cur = null;
        try {
            cur = cr.query(
                childrenUri,
                new String[] {
                    DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                    DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                    DocumentsContract.Document.COLUMN_MIME_TYPE
                },
                null, null, null
            );
            if (cur == null) return;
            while (cur.moveToNext()) {
                String childDocId = cur.getString(0);
                String rawName = cur.getString(1);
                String mime = cur.getString(2);
                if (childDocId == null) continue;
                String safeName = sanitizeChildName(rawName, "item_" + fileCounter[0]);
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    if (safeName.startsWith(".")) continue;
                    copyTreeNodeToDir(cr, treeUri, childDocId, new File(dstDir, safeName), depth + 1, fileCounter, totalFiles, byteState);
                } else {
                    int fidx = fileCounter[0]++;
                    Uri childUri = DocumentsContract.buildDocumentUriUsingTree(treeUri, childDocId);
                    copySingleUriToFile(cr, childUri, new File(dstDir, safeName), safeName, byteState, fidx, totalFiles);
                }
            }
        } catch (Throwable t) {
            if (sLibLoaded) {
                nativeOnImportProgress(0, "Error reading Android folder contents.");
            }
        } finally {
            if (cur != null) {
                try { cur.close(); } catch (Throwable ignore) {}
            }
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != REQ_OPEN_DOCUMENT && requestCode != REQ_OPEN_DOCUMENT_TREE) return;
        if (resultCode != Activity.RESULT_OK || data == null) {
            if (sLibLoaded) nativeOnImportProgress(0, "Android media selection cancelled.");
            return;
        }
        final ContentResolver cr = getContentResolver();
        final File cacheDir = getCacheDir();
        if (cr == null || cacheDir == null) return;

        if (requestCode == REQ_OPEN_DOCUMENT_TREE) {
            final Uri treeUri = data.getData();
            if (treeUri == null) {
                if (sLibLoaded) nativeOnImportProgress(0, "No folder selected.");
                return;
            }
            try {
                cr.takePersistableUriPermission(treeUri, Intent.FLAG_GRANT_READ_URI_PERMISSION);
            } catch (Throwable ignore) {}
            Thread worker = new Thread(new Runnable() {
                @Override
                public void run() {
                    try {
                        if (sLibLoaded) nativeOnImportProgress(2, "Indexing selected folder from Android storage...");
                        File stageDir = new File(cacheDir, "import_staging");
                        deleteRecursive(stageDir);
                        if (!stageDir.exists()) stageDir.mkdirs();
                        String rootDocId = DocumentsContract.getTreeDocumentId(treeUri);
                        int totalFiles = countTreeFiles(cr, treeUri, rootDocId, 0);
                        int[] count = new int[] { 0 };
                        long[] byteState = new long[] { 0L, 0L, 0L };
                        copyTreeNodeToDir(cr, treeUri, rootDocId, stageDir, 0, count, totalFiles, byteState);
                        if (sLibLoaded) {
                            nativeOnImportProgress(36, "Folder staged (" + count[0] + " files). Importing assets...");
                            nativeOnImportStaged(stageDir.getAbsolutePath());
                        }
                    } catch (Throwable t) {
                        if (sLibLoaded) nativeOnImportProgress(0, "Failed staging selected Android folder.");
                    }
                }
            }, "HGImportStage");
            worker.start();
            return;
        }

        final Uri singleUri = data.getData();
        final ClipData clip = data.getClipData();
        final int clipCount = (clip != null) ? clip.getItemCount() : 0;
        if (singleUri == null && clipCount <= 0) {
            if (sLibLoaded) nativeOnImportProgress(0, "No files selected.");
            return;
        }

        final Uri[] uris = (clipCount > 0) ? new Uri[clipCount] : new Uri[] { singleUri };
        if (clipCount > 0) {
            for (int i = 0; i < clipCount; i++) {
                ClipData.Item item = clip.getItemAt(i);
                uris[i] = (item != null) ? item.getUri() : null;
            }
        }

        Thread worker = new Thread(new Runnable() {
            @Override
            public void run() {
                try {
                    if (sLibLoaded) nativeOnImportProgress(2, "Staging selected file(s) from storage...");
                    File stageDir = new File(cacheDir, "import_staging");
                    deleteRecursive(stageDir);
                    if (!stageDir.exists()) stageDir.mkdirs();
                    long grandTotal = 0L;
                    for (int i = 0; i < uris.length; i++) {
                        if (uris[i] != null) grandTotal += queryUriSize(cr, uris[i]);
                    }
                    long[] byteState = new long[] { 0L, grandTotal, 0L };
                    for (int i = 0; i < uris.length; i++) {
                        if (uris[i] != null) copyUriToDir(cr, uris[i], stageDir, i, uris.length, byteState);
                    }
                    if (sLibLoaded) {
                        nativeOnImportProgress(36, "Media staged. Unpacking & importing assets...");
                        nativeOnImportStaged(stageDir.getAbsolutePath());
                    }
                } catch (Throwable t) {
                    if (sLibLoaded) nativeOnImportProgress(0, "Failed staging selected file(s).");
                }
            }
        }, "HGImportStage");
        worker.start();
    }

    private static final class HGInputConnection extends BaseInputConnection {
        private String mComposing = "";

        public HGInputConnection(View targetView) {
            super(targetView, false);
        }

        private void applyTextReplace(String oldStr, String newStr) {
            int common = 0;
            int minLen = (oldStr.length() < newStr.length()) ? oldStr.length() : newStr.length();
            while (common < minLen && oldStr.charAt(common) == newStr.charAt(common)) {
                common++;
            }
            int delCount = oldStr.length() - common;
            for (int i = 0; i < delCount; i++) {
                nativeOnKey(0, 67, 0, 0);
                nativeOnKey(1, 67, 0, 0);
            }
            if (common < newStr.length()) {
                nativeOnText(newStr.substring(common));
            }
        }

        @Override
        public boolean commitText(CharSequence text, int newCursorPosition) {
            String s = (text != null) ? text.toString() : "";
            if (sLibLoaded) {
                applyTextReplace(mComposing, s);
            }
            mComposing = "";
            return true;
        }

        @Override
        public boolean setComposingText(CharSequence text, int newCursorPosition) {
            String s = (text != null) ? text.toString() : "";
            if (sLibLoaded) {
                applyTextReplace(mComposing, s);
            }
            mComposing = s;
            return true;
        }

        @Override
        public boolean finishComposingText() {
            mComposing = "";
            return true;
        }

        @Override
        public boolean deleteSurroundingText(int beforeLength, int afterLength) {
            if (sLibLoaded && beforeLength > 0) {
                for (int i = 0; i < beforeLength; i++) {
                    nativeOnKey(0, 67, 0, 0); /* KEYCODE_DEL down */
                    nativeOnKey(1, 67, 0, 0); /* KEYCODE_DEL up   */
                }
                return true;
            }
            return super.deleteSurroundingText(beforeLength, afterLength);
        }

        @Override
        public boolean deleteSurroundingTextInCodePoints(int beforeLength, int afterLength) {
            if (sLibLoaded && beforeLength > 0) {
                for (int i = 0; i < beforeLength; i++) {
                    nativeOnKey(0, 67, 0, 0);
                    nativeOnKey(1, 67, 0, 0);
                }
                return true;
            }
            return super.deleteSurroundingTextInCodePoints(beforeLength, afterLength);
        }

        @Override
        public boolean sendKeyEvent(KeyEvent event) {
            if (sLibLoaded && event != null) {
                int action = event.getAction();
                if (action == 0 || action == 1) {
                    nativeOnKey(action, event.getKeyCode(), event.getRepeatCount(), event.getUnicodeChar());
                    return true;
                }
            }
            return super.sendKeyEvent(event);
        }

        @Override
        public boolean performEditorAction(int actionCode) {
            if (sLibLoaded) {
                nativeOnKey(0, 66, 0, 0); /* KEYCODE_ENTER down */
                nativeOnKey(1, 66, 0, 0); /* KEYCODE_ENTER up   */
            }
            setTextInputActive(0);
            return true;
        }
    }

    private static final class HGSurfaceView extends SurfaceView {
        public HGSurfaceView(Context context) {
            super(context);
        }

        @Override
        public PointerIcon onResolvePointerIcon(MotionEvent event, int pointerIndex) {
            try {
                return PointerIcon.getSystemIcon(getContext(), PointerIcon.TYPE_NULL);
            } catch (Throwable t) {
                return null;
            }
        }

        @Override
        public boolean onCheckIsTextEditor() {
            return sTextInputActive;
        }

        @Override
        public InputConnection onCreateInputConnection(EditorInfo outAttrs) {
            if (!sTextInputActive) return null;
            if (outAttrs != null) {
                /* TYPE_CLASS_TEXT (0x1) | TYPE_TEXT_VARIATION_VISIBLE_PASSWORD (0x90) | TYPE_TEXT_FLAG_NO_SUGGESTIONS (0x80000):
                 * Shows top number row + immediate character-by-character commit (including '.' and ':') on Samsung Keyboard & Gboard! */
                outAttrs.inputType = 0x00080091;
                /* IME_FLAG_NO_EXTRACT_UI (0x10000000) | IME_FLAG_NO_FULLSCREEN (0x02000000) | IME_ACTION_DONE (0x06):
                 * Keeps the game screen and IP:Port / Player Name textboxes visible above the landscape keyboard! */
                outAttrs.imeOptions = 0x12000006;
            }
            return new HGInputConnection(this);
        }
    }

    private static int androidBtnToSdl(int mb) {
        if ((mb & 2) != 0) return 3; /* BUTTON_SECONDARY -> SDL_BUTTON_RIGHT */
        if ((mb & 4) != 0) return 2; /* BUTTON_TERTIARY  -> SDL_BUTTON_MIDDLE */
        return 1;                    /* BUTTON_PRIMARY   -> SDL_BUTTON_LEFT */
    }

    private void applyImmersiveFullscreen() {
        try {
            Window w = getWindow();
            if (w != null) {
                if (Build.VERSION.SDK_INT >= 28) {
                    try {
                        WindowManager.LayoutParams lp = w.getAttributes();
                        if (lp != null) {
                            /* API 30+: LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS (3); API 28-29: SHORT_EDGES (1) */
                            int desiredMode = (Build.VERSION.SDK_INT >= 30)
                                ? WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS
                                : WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
                            if (lp.layoutInDisplayCutoutMode != desiredMode) {
                                lp.layoutInDisplayCutoutMode = desiredMode;
                                w.setAttributes(lp);
                            }
                        }
                    } catch (Throwable ct) {
                    }
                }
                View decor = w.getDecorView();
                if (decor != null) {
                    /* SYSTEM_UI_FLAG_IMMERSIVE_STICKY | HIDE_NAVIGATION | FULLSCREEN | LAYOUT_STABLE | LAYOUT_HIDE_NAVIGATION | LAYOUT_FULLSCREEN */
                    decor.setSystemUiVisibility(0x00001706);
                }
            }
        } catch (Throwable t) {
        }
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            applyImmersiveFullscreen();
        }
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        sInstance = this;
        if (!sLibLoaded) {
            finish();
            return;
        }
        try {
            requestWindowFeature(Window.FEATURE_NO_TITLE);
            getWindow().setFlags(
                WindowManager.LayoutParams.FLAG_FULLSCREEN | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON,
                WindowManager.LayoutParams.FLAG_FULLSCREEN | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON
            );
            applyImmersiveFullscreen();

            try {
                sDeviceVibrator = (Vibrator)getSystemService("vibrator");
            } catch (Throwable vt) {
            }
            mSurfaceView = new HGSurfaceView(this);
            mSurfaceView.getHolder().addCallback(this);
            mSurfaceView.setFocusable(true);
            mSurfaceView.setFocusableInTouchMode(true);
            mSurfaceView.setOnTouchListener(this);
            mSurfaceView.setOnGenericMotionListener(this);
            try {
                mSurfaceView.setPointerIcon(PointerIcon.getSystemIcon(this, PointerIcon.TYPE_NULL));
            } catch (Throwable pt) {
            }
            setContentView(mSurfaceView);
            mSurfaceView.requestFocus();

            final File filesDir = getFilesDir();
            final File assetsDir = new File(filesDir, "assets");

            if (sGameThread == null || !sGameThread.isAlive()) {
                Runnable gameRunner = new Runnable() {
                    @Override
                    public void run() {
                        try {
                            if (!assetsDir.exists()) assetsDir.mkdirs();
                            nativeInit(filesDir.getAbsolutePath());
                            finish();
                        } catch (Throwable t) {
                        }
                    }
                };
                sGameThread = new Thread(null, gameRunner, "HGGameThread", 8L * 1024L * 1024L);
                sGameThread.start();
            }
        } catch (Throwable t) {
        }
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        if (!sLibLoaded) return;
        Surface s = holder.getSurface();
        int vw = (mSurfaceView != null && mSurfaceView.getWidth() > 0) ? mSurfaceView.getWidth() : 0;
        int vh = (mSurfaceView != null && mSurfaceView.getHeight() > 0) ? mSurfaceView.getHeight() : 0;
        nativeSetSurface(s, vw, vh);
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        if (!sLibLoaded) return;
        int vw = (mSurfaceView != null && mSurfaceView.getWidth() > 0) ? mSurfaceView.getWidth() : width;
        int vh = (mSurfaceView != null && mSurfaceView.getHeight() > 0) ? mSurfaceView.getHeight() : height;
        nativeSetSurface(holder.getSurface(), vw, vh);
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        if (!sLibLoaded || sInstance != this) return;
        nativeSetSurface(null, 0, 0);
    }

    @Override
    public boolean onTouch(View v, MotionEvent event) {
        if (!sLibLoaded || event == null) return false;
        int action = event.getActionMasked();
        float x = event.getX();
        float y = event.getY();
        float vw = (float)v.getWidth();
        float vh = (float)v.getHeight();
        int isMouse = ((event.getSource() & 0x2002) == 0x2002) ? 1 : 0;

        nativeOnMouse(0, 0, x, y, vw, vh, 0, isMouse);

        if (action == 0) { /* ACTION_DOWN */
            int bs = event.getButtonState() & 7;
            if (bs == 0) bs = 1;
            int newlyDown = bs & ~mButtonsDown;
            if (newlyDown != 0) {
                mButtonsDown |= newlyDown;
                nativeOnMouse(1, androidBtnToSdl(newlyDown), x, y, vw, vh, 0, isMouse);
            }
        } else if (action == 1 || action == 3) { /* ACTION_UP / ACTION_CANCEL */
            if (mButtonsDown != 0) {
                if ((mButtonsDown & 1) != 0) nativeOnMouse(2, 1, x, y, vw, vh, 0, isMouse);
                if ((mButtonsDown & 2) != 0) nativeOnMouse(2, 3, x, y, vw, vh, 0, isMouse);
                if ((mButtonsDown & 4) != 0) nativeOnMouse(2, 2, x, y, vw, vh, 0, isMouse);
                mButtonsDown = 0;
            }
        }
        return true;
    }

    @Override
    public boolean onGenericMotion(View v, MotionEvent event) {
        if (!sLibLoaded || event == null) return false;
        int src = event.getSource();
        int action = event.getActionMasked();

        /* Joystick / Gamepad analog sticks, triggers, and hat D-Pad (SOURCE_JOYSTICK = 0x01000010) */
        if ((src & 0x01000010) == 0x01000010 && action == 2) {
            float lx = event.getAxisValue(0);  /* AXIS_X */
            float ly = event.getAxisValue(1);  /* AXIS_Y */
            float rx = event.getAxisValue(11); /* AXIS_Z (Right Stick X) */
            if (rx > -0.05f && rx < 0.05f) {
                float rxAlt = event.getAxisValue(12); /* AXIS_RX fallback */
                if (rxAlt < -0.05f || rxAlt > 0.05f) rx = rxAlt;
            }
            float ry = event.getAxisValue(14); /* AXIS_RZ (Right Stick Y) */
            if (ry > -0.05f && ry < 0.05f) {
                float ryAlt = event.getAxisValue(13); /* AXIS_RY fallback */
                if (ryAlt < -0.05f || ryAlt > 0.05f) ry = ryAlt;
            }
            float hx = event.getAxisValue(15); /* AXIS_HAT_X */
            float hy = event.getAxisValue(16); /* AXIS_HAT_Y */
            float lt = event.getAxisValue(17); /* AXIS_LTRIGGER */
            float br = event.getAxisValue(23); /* AXIS_BRAKE */
            if (br > lt) lt = br;
            float rt = event.getAxisValue(18); /* AXIS_RTRIGGER */
            float gs = event.getAxisValue(22); /* AXIS_GAS */
            if (gs > rt) rt = gs;
            nativeOnPadAxes(event.getDeviceId(), lx, ly, rx, ry, hx, hy, lt, rt);
            return true;
        }

        float x = event.getX();
        float y = event.getY();
        float vw = (float)v.getWidth();
        float vh = (float)v.getHeight();

        if (action == 7 || action == 9 || action == 10) { /* ACTION_HOVER_MOVE / ENTER / EXIT */
            nativeOnMouse(0, 0, x, y, vw, vh, 0, 1);
            return true;
        } else if (action == 11) { /* ACTION_BUTTON_PRESS */
            int ab = event.getActionButton() & 7;
            if (ab != 0 && (mButtonsDown & ab) == 0) {
                mButtonsDown |= ab;
                nativeOnMouse(0, 0, x, y, vw, vh, 0, 1);
                nativeOnMouse(1, androidBtnToSdl(ab), x, y, vw, vh, 0, 1);
            }
            return true;
        } else if (action == 12) { /* ACTION_BUTTON_RELEASE */
            int ab = event.getActionButton() & 7;
            if (ab != 0 && (mButtonsDown & ab) != 0) {
                mButtonsDown &= ~ab;
                nativeOnMouse(0, 0, x, y, vw, vh, 0, 1);
                nativeOnMouse(2, androidBtnToSdl(ab), x, y, vw, vh, 0, 1);
            }
            return true;
        } else if (action == 8) { /* ACTION_SCROLL (AXIS_VSCROLL = 9) */
            float vs = event.getAxisValue(9);
            if (vs > 0.1f)       nativeOnMouse(3, 0, x, y, vw, vh,  1, 1);
            else if (vs < -0.1f) nativeOnMouse(3, 0, x, y, vw, vh, -1, 1);
            return true;
        }
        return false;
    }

    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (!sLibLoaded || event == null) return super.dispatchKeyEvent(event);
        int keyCode = event.getKeyCode();
        if (keyCode == 24 || keyCode == 25 || keyCode == 164) {
            return super.dispatchKeyEvent(event);
        }
        int src = event.getSource();
        if (keyCode == 4 && (src & 0x2002) == 0x2002) {
            return true;
        }
        int action = event.getAction();
        boolean isPadBtn = (keyCode >= 96 && keyCode <= 110) ||
                           ((keyCode >= 19 && keyCode <= 22) && ((src & 0x401) == 0x401 || (src & 0x01000010) == 0x01000010));
        if (isPadBtn && (action == 0 || action == 1)) {
            if (action == 0 && event.getRepeatCount() > 0) return true;
            nativeOnPadButton(event.getDeviceId(), keyCode, (action == 0) ? 1 : 0);
            return true;
        }
        if (action == 0 || action == 1) {
            nativeOnKey(action, keyCode, event.getRepeatCount(), event.getUnicodeChar());
            return true;
        }
        return super.dispatchKeyEvent(event);
    }
}
