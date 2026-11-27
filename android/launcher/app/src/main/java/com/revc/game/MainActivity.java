package com.revc.game;

import android.app.Activity;
import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Bundle;
import android.provider.DocumentsContract;
import android.view.Gravity;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;

public class MainActivity extends Activity {
    private static final int PICK_GAME_FOLDER = 1;
    private static final String PREFS = "vice_reworked";
    private static final String GAME_PATH_EXTRA = "com.revc.game.GAME_PATH";
    private TextView status;
    private File gameRoot;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        gameRoot = new File(getExternalFilesDir(null), "ViceCity");

        LinearLayout layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        layout.setGravity(Gravity.CENTER);
        layout.setPadding(32, 32, 32, 32);
        TextView title = new TextView(this);
        title.setText("VICE REWORKED");
        title.setTextSize(30);
        title.setGravity(Gravity.CENTER);
        layout.addView(title);
        status = new TextView(this);
        status.setText("Выбери папку с файлами PC-версии Vice City. Нужны data/gta_vc.dat и models/gta3.img.");
        status.setTextSize(16);
        status.setPadding(0, 24, 0, 24);
        layout.addView(status);
        Button choose = new Button(this);
        choose.setText("Выбрать папку игры");
        choose.setOnClickListener(v -> pickFolder());
        layout.addView(choose);
        Button play = new Button(this);
        play.setText("Запустить Vice City");
        play.setOnClickListener(v -> launchGame());
        layout.addView(play);
        setContentView(layout);

        String saved = getPreferences(MODE_PRIVATE).getString("game_root", null);
        if (saved != null) {
            gameRoot = new File(saved);
            status.setText(isGameRoot(gameRoot) ? "Данные игры найдены. Можно запускать." : "Папка игры не найдена — выбери её заново.");
        }
    }

    private void pickFolder() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
        startActivityForResult(intent, PICK_GAME_FOLDER);
    }

    @Override protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != PICK_GAME_FOLDER || resultCode != RESULT_OK || data == null || data.getData() == null) return;
        Uri tree = data.getData();
        try {
            getContentResolver().takePersistableUriPermission(tree, Intent.FLAG_GRANT_READ_URI_PERMISSION);
            File staging = new File(gameRoot.getParentFile(), "ViceCity.importing");
            deleteTree(staging);
            if (!copyTree(tree, staging) || !isGameRoot(staging)) {
                deleteTree(staging);
                status.setText("Не нашёл data/gta_vc.dat и models/gta3.img. Выбери корневую папку игры.");
                return;
            }
            deleteTree(gameRoot);
            if (!staging.renameTo(gameRoot)) throw new Exception("Не удалось сохранить файлы игры");
            getPreferences(MODE_PRIVATE).edit().putString("game_root", gameRoot.getAbsolutePath()).apply();
            status.setText("Данные скопированы. Теперь нажми «Запустить Vice City».");
        } catch (Exception e) {
            status.setText("Импорт не удался: " + e.getMessage());
        }
    }

    private boolean copyTree(Uri tree, File dest) throws Exception {
        dest.mkdirs();
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, DocumentsContract.getTreeDocumentId(tree));
        try (Cursor cursor = getContentResolver().query(children,
                new String[]{DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME, DocumentsContract.Document.COLUMN_MIME_TYPE}, null, null, null)) {
            if (cursor == null) return false;
            while (cursor.moveToNext()) {
                String id = cursor.getString(0), name = cursor.getString(1), mime = cursor.getString(2);
                Uri child = DocumentsContract.buildDocumentUriUsingTree(tree, id);
                File out = new File(dest, name);
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    if (!copyTree(child, out)) return false;
                } else {
                    try (InputStream in = getContentResolver().openInputStream(child);
                         FileOutputStream stream = new FileOutputStream(out)) {
                        if (in == null) return false;
                        byte[] buffer = new byte[1024 * 256];
                        int count;
                        while ((count = in.read(buffer)) >= 0) stream.write(buffer, 0, count);
                    }
                }
            }
        }
        return true;
    }

    private static boolean isGameRoot(File root) {
        return findFileIgnoreCase(root, new String[]{"data", "gta_vc.dat"}) != null
                && findFileIgnoreCase(root, new String[]{"models", "gta3.img"}) != null;
    }

    private static File findFileIgnoreCase(File root, String[] parts) {
        File current = root;
        for (String part : parts) {
            File[] children = current.listFiles();
            if (children == null) return null;
            File match = null;
            for (File child : children) {
                if (child.getName().equalsIgnoreCase(part)) { match = child; break; }
            }
            if (match == null) return null;
            current = match;
        }
        return current.isFile() ? current : null;
    }

    private void launchGame() {
        if (!isGameRoot(gameRoot)) {
            status.setText("Сначала выбери папку с данными Vice City.");
            return;
        }
        Intent intent = new Intent(this, org.libsdl.app.SDLActivity.class);
        intent.putExtra(GAME_PATH_EXTRA, gameRoot.getAbsolutePath());
        startActivity(intent);
    }

    private static void deleteTree(File file) {
        if (file.isDirectory()) {
            File[] children = file.listFiles();
            if (children != null) for (File child : children) deleteTree(child);
        }
        file.delete();
    }
}
