package org.cutora;

import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.MediaStore;
import java.io.File;
import java.io.FileInputStream;
import java.io.InputStream;
import java.io.OutputStream;

// Puts a finished export where the phone's gallery and music apps find it: Movies/Cutora or Music/Cutora.
public class Gallery {
    // Returns the content:// address of the published file, or "" when it stays where it was made.
    public static String publish(Context context, String path, String mime) {
        if (Build.VERSION.SDK_INT < 29) // before Android 10 this needs a storage permission; the file stays in the app's folder
            return "";
        File source = new File(path);
        ContentResolver resolver = context.getContentResolver();
        boolean audio = mime.startsWith("audio/");
        Uri collection = audio ? MediaStore.Audio.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY)
                               : MediaStore.Video.Media.getContentUri(MediaStore.VOLUME_EXTERNAL_PRIMARY);
        ContentValues values = new ContentValues();
        values.put(MediaStore.MediaColumns.DISPLAY_NAME, source.getName());
        values.put(MediaStore.MediaColumns.MIME_TYPE, mime);
        values.put(MediaStore.MediaColumns.RELATIVE_PATH, (audio ? Environment.DIRECTORY_MUSIC : Environment.DIRECTORY_MOVIES) + "/Cutora");
        values.put(MediaStore.MediaColumns.IS_PENDING, 1);
        Uri uri = null;
        try {
            uri = resolver.insert(collection, values);
            if (uri == null)
                return "";
            try (InputStream in = new FileInputStream(source); OutputStream out = resolver.openOutputStream(uri)) {
                byte[] buffer = new byte[1 << 20];
                for (int n; (n = in.read(buffer)) > 0; )
                    out.write(buffer, 0, n);
            }
            values.clear();
            values.put(MediaStore.MediaColumns.IS_PENDING, 0);
            resolver.update(uri, values, null, null);
            source.delete();
            return uri.toString();
        } catch (Exception e) {
            if (uri != null)
                resolver.delete(uri, null, null);
            return "";
        }
    }
}
