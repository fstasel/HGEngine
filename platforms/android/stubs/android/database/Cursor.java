package android.database;

public interface Cursor {
    boolean moveToFirst();
    boolean moveToNext();
    int getColumnIndex(String columnName);
    boolean isNull(int columnIndex);
    long getLong(int columnIndex);
    String getString(int columnIndex);
    void close();
}
