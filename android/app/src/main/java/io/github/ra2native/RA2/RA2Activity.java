package io.github.ra2native.RA2;

import android.app.Activity;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.provider.DocumentsContract;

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
 */
public class RA2Activity extends SDLActivity {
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
                String path = "";
                if (tree != null && destination != null) {
                    File dir = new File(destination);
                    if (dir.mkdirs() || dir.isDirectory()) {
                        try {
                            copyTree(activity, tree, DocumentsContract.getTreeDocumentId(tree), dir);
                            path = dir.getAbsolutePath();
                        } catch (Exception e) {
                            path = "";
                        }
                    }
                }
                nativeFolderChosen(path);
            }
        }, "RA2-import").start();
    }

    private static void copyTree(Activity activity, Uri tree, String documentId, File out) throws Exception {
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, documentId);
        try (Cursor c = activity.getContentResolver().query(children, new String[]{
                DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE}, null, null, null)) {
            if (c == null) {
                return;
            }
            while (c.moveToNext()) {
                String id = c.getString(0);
                String name = c.getString(1);
                String mime = c.getString(2);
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
                            continue;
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
