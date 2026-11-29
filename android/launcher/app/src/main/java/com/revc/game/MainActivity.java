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
import java.io.IOException;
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

        android.widget.ScrollView scroll = new android.widget.ScrollView(this);
        scroll.setFillViewport(true);
        scroll.setBackground(new android.graphics.drawable.GradientDrawable(
            android.graphics.drawable.GradientDrawable.Orientation.TL_BR,
            new int[]{0xff101525, 0xff25203c, 0xff14383e}));
        getWindow().setStatusBarColor(0xff101525);
        getWindow().setNavigationBarColor(0xff101525);
        LinearLayout layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        int padding = (int)(24 * getResources().getDisplayMetrics().density);
        layout.setPadding(padding, padding, padding, padding);
        scroll.addView(layout);
        label(layout, "FBOX  /  ANDROID", 14, 0xff60e6db);
        label(layout, "VICE\nREWORKED", 38, 0xffff65ad);
        label(layout, "Твой город. Твои правила.", 17, 0xffffffff);
        status = label(layout, "Выбери файлы PC-версии: data/gta_vc.dat и models/gta3.img.", 15, 0xffb8c4d8);
        Button play = new Button(this);
        play.setText("▶  Играть");
        play.setOnClickListener(v -> launchGame()); layout.addView(play);
        Button choose = new Button(this);
        choose.setText("Импортировать папку игры");
        choose.setOnClickListener(v -> { if (!importing) pickFolder(); }); layout.addView(choose);
        label(layout, "УПРАВЛЕНИЕ", 20, 0xff60e6db);
        slider(layout, "Мёртвая зона", "deadzone", 15, 0, 40);
        slider(layout, "Чувствительность", "sensitivity", 100, 25, 200);
        toggle(layout, "Вибрация геймпада", "vibration");
        toggle(layout, "Не выключать экран в игре", "keep_screen");
        controller = label(layout, "", 15, 0xffb8c4d8);
        diagnostics = label(layout, "Проверка геймпада: нажми кнопку или отклони стик.\nКрестовина — навигация, A — выбор.", 15, 0xff60e6db);
        setContentView(scroll);
        play.requestFocus();

        String saved = getPreferences(MODE_PRIVATE).getString("game_root", null);
        if (saved != null) {
            gameRoot = new File(saved);
            status.setText(isGameRoot(gameRoot) ? "Данные игры найдены. Можно запускать." : "Папка игры не найдена — выбери её заново.");
        }
    }

    private boolean importing;
    private TextView controller, diagnostics;
    private TextView label(LinearLayout parent, String text, int size, int color) {
        TextView v = new TextView(this); v.setText(text); v.setTextSize(size);
        v.setTextColor(color); v.setPadding(0, 16, 0, 16); parent.addView(v); return v;
    }
    private void toggle(LinearLayout parent, String title, String key) {
        android.widget.Switch v = new android.widget.Switch(this);
        v.setText(title); v.setTextColor(0xffffffff);
        v.setChecked(getPreferences(MODE_PRIVATE).getBoolean(key, true));
        v.setOnCheckedChangeListener((button, checked) -> getPreferences(MODE_PRIVATE).edit().putBoolean(key, checked).apply());
        parent.addView(v);
    }
    private void slider(LinearLayout parent, String title, String key, int fallback, int min, int max) {
        TextView value = label(parent, title, 16, 0xffffffff);
        android.widget.SeekBar bar = new android.widget.SeekBar(this); bar.setMax(max-min);
        int saved = Math.max(min, Math.min(max, getPreferences(MODE_PRIVATE).getInt(key, fallback)));
        bar.setProgress(saved-min); value.setText(title + ": " + saved + "%");
        bar.setContentDescription(title);
        bar.setOnSeekBarChangeListener(new android.widget.SeekBar.OnSeekBarChangeListener() {
            public void onProgressChanged(android.widget.SeekBar b, int n, boolean user) {
                value.setText(title + ": " + (n+min) + "%");
                if (user) getPreferences(MODE_PRIVATE).edit().putInt(key, n+min).apply();
            }
            public void onStartTrackingTouch(android.widget.SeekBar b) {}
            public void onStopTrackingTouch(android.widget.SeekBar b) {}
        }); parent.addView(bar);
    }
    @Override public boolean dispatchKeyEvent(android.view.KeyEvent event) {
        if (event.getDevice() != null && event.getDevice().supportsSource(android.view.InputDevice.SOURCE_GAMEPAD)) {
            diagnostics.setText("Кнопка: " + android.view.KeyEvent.keyCodeToString(event.getKeyCode()));
            if (event.getKeyCode() == android.view.KeyEvent.KEYCODE_BUTTON_A) {
                android.view.View focus = getCurrentFocus();
                if (event.getAction() == android.view.KeyEvent.ACTION_UP && focus != null) focus.performClick();
                return true;
            }
        }
        return super.dispatchKeyEvent(event);
    }
    @Override public boolean dispatchGenericMotionEvent(android.view.MotionEvent e) {
        if (e.isFromSource(android.view.InputDevice.SOURCE_JOYSTICK)) {
            controller.setText("Геймпад: " + (e.getDevice() == null ? "—" : e.getDevice().getName()));
            diagnostics.setText(String.format(java.util.Locale.ROOT, "LX %+.2f  LY %+.2f\nRX %+.2f  RY %+.2f\nLT %.2f  RT %.2f",
                e.getAxisValue(0), e.getAxisValue(1), e.getAxisValue(11), e.getAxisValue(14), e.getAxisValue(17), e.getAxisValue(18)));
        }
        return super.dispatchGenericMotionEvent(e);
    }
    private void pickFolder() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION);
        startActivityForResult(intent, PICK_GAME_FOLDER);
    }

    @Override protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (requestCode != PICK_GAME_FOLDER || resultCode != RESULT_OK || data == null || data.getData() == null) return;
        if (importing) return;
        importing = true;
        status.setText("Импорт файлов… Не закрывай приложение.");
        setRequestedOrientation(android.content.pm.ActivityInfo.SCREEN_ORIENTATION_LOCKED);
        Uri tree = data.getData();
        new Thread(() -> {
        try {
            File staging = new File(gameRoot.getParentFile(), "ViceCity.importing");
            deleteTree(staging);
            if (!copyTree(tree, staging) || !isGameRoot(staging)) {
                deleteTree(staging);
                showStatus("Не нашёл data/gta_vc.dat и models/gta3.img. Выбери корневую папку игры.");
                return;
            }
            File backup = new File(gameRoot.getParentFile(), "ViceCity.backup");
            if (backup.exists()) throw new Exception("Обнаружена резервная копия ViceCity.backup — сохрани её перед импортом");
            boolean previous = gameRoot.exists();
            if (previous && !gameRoot.renameTo(backup)) throw new Exception("Не удалось сохранить прежнюю установку");
            if (!staging.renameTo(gameRoot)) {
                if (previous) backup.renameTo(gameRoot);
                throw new Exception("Не удалось сохранить файлы игры");
            }
            deleteTree(backup);
            getPreferences(MODE_PRIVATE).edit().putString("game_root", gameRoot.getAbsolutePath()).apply();
            showStatus("Данные скопированы. Нажми «Играть».");
        } catch (Exception e) {
            showStatus("Импорт не удался: " + e.getMessage());
        } finally {
            deleteTree(new File(gameRoot.getParentFile(), "ViceCity.importing"));
            runOnUiThread(() -> {
                importing = false;
                if (!isDestroyed()) setRequestedOrientation(android.content.pm.ActivityInfo.SCREEN_ORIENTATION_UNSPECIFIED);
            });
        }
        }, "ViceCity-import").start();
    }

    private void showStatus(String text) { runOnUiThread(() -> { if (!isDestroyed()) status.setText(text); }); }

    private boolean copyTree(Uri tree, File dest) throws Exception {
        if (!dest.isDirectory() && !dest.mkdirs()) throw new IOException("Не удалось создать папку");
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, (DocumentsContract.isDocumentUri(this, tree) ? DocumentsContract.getDocumentId(tree) : DocumentsContract.getTreeDocumentId(tree)));
        try (Cursor cursor = getContentResolver().query(children,
                new String[]{DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME, DocumentsContract.Document.COLUMN_MIME_TYPE}, null, null, null)) {
            if (cursor == null) return false;
            while (cursor.moveToNext()) {
                String id = cursor.getString(0), name = cursor.getString(1), mime = cursor.getString(2);
                Uri child = DocumentsContract.buildDocumentUriUsingTree(tree, id);
                if (name == null || name.equals(".") || name.equals("..") || name.contains("/") || name.contains("\\"))
                    throw new IOException("Недопустимое имя файла");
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
        if (importing || !isGameRoot(gameRoot)) {
            status.setText("Сначала выбери папку с данными Vice City.");
            return;
        }
        Intent intent = new Intent(this, org.libsdl.app.SDLActivity.class);
        intent.putExtra(GAME_PATH_EXTRA, gameRoot.getAbsolutePath());
        intent.putExtra("com.revc.game.DEADZONE", getPreferences(MODE_PRIVATE).getInt("deadzone", 15) / 100.0f);
        intent.putExtra("com.revc.game.SENSITIVITY", getPreferences(MODE_PRIVATE).getInt("sensitivity", 100) / 100.0f);
        intent.putExtra("com.revc.game.VIBRATION", getPreferences(MODE_PRIVATE).getBoolean("vibration", true));
        intent.putExtra("com.revc.game.KEEP_SCREEN", getPreferences(MODE_PRIVATE).getBoolean("keep_screen", true));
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
