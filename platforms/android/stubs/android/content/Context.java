package android.content;
import android.content.res.AssetManager;
import android.content.res.Resources;
import java.io.File;
public abstract class Context {
    public File getFilesDir() { return null; }
    public File getCacheDir() { return null; }
    public File getExternalFilesDir(String type) { return null; }
    public AssetManager getAssets() { return null; }
    public ContentResolver getContentResolver() { return null; }
    public Resources getResources() { return null; }
    public Object getSystemService(String name) { return null; }
}
