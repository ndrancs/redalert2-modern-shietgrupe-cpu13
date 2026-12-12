package io.github.ra2native.RA2;

import android.app.Activity;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.provider.DocumentsContract;
import android.util.Log;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * SDL's activity plus the Storage Access Framework folder picker the native game-file importer
 * uses (hostos::pick_import_folder in platform/android). The picked folder tree is copied into
 * the app's own staging folder; the native import (app_mode.hpp import_game_files) then reads it
 * and copies the game's data files into its GameData folder, so the user's folder is never
 * modified and no storage permission is needed.
 *
 * The copy is transactional: it goes into a fresh temporary folder, and only a complete tree
 * replaces the staging folder (RA2Activity's ImportSource). A cancelled or failed copy changes
 * nothing, and GameData is only replaced by the native import after the staged files validate.
 */
public class RA2Activity extends SDLActivity {
    private static final String TAG = "RA2Import";
    private static final int REQUEST_TREE = 0x5241;   // 'RA'
    private static RA2Activity instance;
    private static String pendingDestination;

    // Implemented in platform/android/host_android.cpp: the staging folder, or "" when the
    // user cancelled or the copy failed.
    public static native void nativeFolderChosen(String path);

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        instance = this;
    }

    @Override
    protected void onDestroy() {
        if (instance == this) {
            instance = null;
        }
        super.onDestroy();
    }

    /**
     * Opens the system folder picker and copies the chosen tree into destination.
     * Returns false when the activity does not exist yet.
     */
    public static boolean pickFolder(final String destination) {
        final RA2Activity activity = instance;
        if (activity == null) {
            return false;
        }
        pendingDestination = destination;
        activity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
                        | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
                activity.startActivityForResult(intent, REQUEST_TREE);
            }
        });
        return true;
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode != REQUEST_TREE) {
            super.onActivityResult(requestCode, resultCode, data);
            return;
        }
        final Uri tree = resultCode == RESULT_OK && data != null ? data.getData() : null;
        final String destination = pendingDestination;
        pendingDestination = null;
        final Activity activity = this;
        // The copy runs off the UI thread; the native side waits for the callback.
        new Thread(new Runnable() {
            @Override
            public void run() {
                String path = copyTransactional(activity, tree, destination);
                nativeFolderChosen(path);
            }
        }, "RA2-import").start();
    }

    /**
     * Copies the picked tree into a fresh temporary folder and swaps it in as the staging folder
     * only when every file was copied and at least one arrived. Returns the staging folder, or
     * "" (the previous staging folder, if any, is untouched).
     */
    private static String copyTransactional(Activity activity, Uri tree, String destination) {
        if (tree == null || destination == null) {
            return "";
        }
        final File target = new File(destination);
        final File temporary = new File(destination + ".tmp");
        deleteTree(temporary);
        if (!temporary.mkdirs() && !temporary.isDirectory()) {
            Log.w(TAG, "cannot create " + temporary);
            return "";
        }
        try {
            copyTree(activity, tree, DocumentsContract.getTreeDocumentId(tree), temporary);
            int files = countFiles(temporary);
            if (files == 0) {
                Log.w(TAG, "the picked folder has no files");
                return "";
            }
            if (!replaceDirectory(temporary, target)) {
                Log.w(TAG, "cannot put " + temporary + " in place of " + target);
                return "";
            }
            Log.i(TAG, "staged " + files + " file(s) in " + target);
            return target.getAbsolutePath();
        } catch (Exception e) {
            Log.w(TAG, "the copy failed", e);
            return "";
        } finally {
            deleteTree(temporary);
        }
    }

    /** target becomes source; the old target is kept until the rename succeeded. */
    private static boolean replaceDirectory(File source, File target) {
        File backup = new File(target.getPath() + ".old");
        deleteTree(backup);
        boolean hadOld = target.exists();
        if (hadOld && !target.renameTo(backup)) {
            return false;
        }
        if (source.renameTo(target)) {
            deleteTree(backup);
            return true;
        }
        if (hadOld) {
            backup.renameTo(target);
        }
        return false;
    }

    private static int countFiles(File dir) {
        int count = 0;
        File[] children = dir.listFiles();
        if (children == null) {
            return 0;
        }
        for (File child : children) {
            count += child.isDirectory() ? countFiles(child) : 1;
        }
        return count;
    }

    private static void deleteTree(File file) {
        if (file == null || !file.exists()) {
            return;
        }
        File[] children = file.listFiles();
        if (children != null) {
            for (File child : children) {
                deleteTree(child);
            }
        }
        //noinspection ResultOfMethodCallIgnored
        file.delete();
    }

    private static void copyTree(Activity activity, Uri tree, String documentId, File out) throws Exception {
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, documentId);
        try (Cursor c = activity.getContentResolver().query(children, new String[]{
                DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE}, null, null, null)) {
            if (c == null) {
                throw new IllegalStateException("the folder listing is unavailable");
            }
            while (c.moveToNext()) {
                String id = c.getString(0);
                String name = c.getString(1);
                String mime = c.getString(2);
                if (name == null || name.equals(".") || name.equals("..") || name.indexOf('/') >= 0) {
                    continue;   // never escape the temporary folder
                }
                File target = new File(out, name);
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    if (target.mkdirs() || target.isDirectory()) {
                        copyTree(activity, tree, id, target);
                    }
                } else {
                    Uri doc = DocumentsContract.buildDocumentUriUsingTree(tree, id);
                    try (InputStream in = activity.getContentResolver().openInputStream(doc);
                         OutputStream os = new FileOutputStream(target)) {
                        if (in == null) {
                            throw new IllegalStateException("cannot open " + name);
                        }
                        byte[] buf = new byte[1 << 16];
                        int n;
                        while ((n = in.read(buf)) > 0) {
                            os.write(buf, 0, n);
                        }
                    }
                }
            }
        }
    }
}
