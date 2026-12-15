package org.maverickhub.app;

import android.content.Intent;
import android.net.Uri;
import android.util.Log;
import android.view.KeyEvent;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.OutputStream;

/**
 * Atividade do hub: o SDLActivity com a escolha de arquivo do sistema.
 *
 * O código nativo (core/host, host_request_file) chama pickFile(); o arquivo
 * escolhido é copiado para a pasta interna do app e entregue ao jogo como um
 * arquivo solto (SDL_DROPFILE), o mesmo caminho do arrastar e soltar do
 * desktop. O hub confere o hash antes de usar.
 */
public class HubActivity extends SDLActivity {
    private static final String TAG = "maverick-hub";
    private static final int REQUEST_PICK_FILE = 4201;

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "main" };
    }

    /**
     * Argumentos de linha de comando para testes:
     * adb shell am start -n org.maverickhub.app/.HubActivity --es args "--recomp on --fibers on"
     */
    @Override
    protected String[] getArguments() {
        Intent intent = getIntent();
        String args = intent != null ? intent.getStringExtra("args") : null;
        if (args == null || args.trim().isEmpty()) return new String[0];
        return args.trim().split("\\s+");
    }

    /**
     * Botão Voltar, de qualquer origem (no Odin ele vem do controle embutido,
     * e o SDL o confundiria com o SELECT do controle, que vira o Select do
     * SNES). Vai para o código nativo como a tecla Voltar do sistema
     * (SDL_SCANCODE_AC_BACK), que abre o menu, e não fecha a atividade.
     */
    @Override
    public boolean dispatchKeyEvent(KeyEvent event) {
        if (event.getKeyCode() == KeyEvent.KEYCODE_BACK) {
            if (event.getAction() == KeyEvent.ACTION_DOWN && event.getRepeatCount() == 0) {
                SDLActivity.onNativeKeyDown(KeyEvent.KEYCODE_BACK);
            } else if (event.getAction() == KeyEvent.ACTION_UP) {
                SDLActivity.onNativeKeyUp(KeyEvent.KEYCODE_BACK);
            }
            return true;
        }
        return super.dispatchKeyEvent(event);
    }

    /** Chamado do código nativo (qualquer thread). */
    public static void pickFile() {
        final SDLActivity activity = (SDLActivity) mSingleton;
        if (activity == null) return;
        activity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
                intent.addCategory(Intent.CATEGORY_OPENABLE);
                intent.setType("*/*");
                try {
                    activity.startActivityForResult(intent, REQUEST_PICK_FILE);
                } catch (Exception e) {
                    Log.e(TAG, "sem seletor de arquivos", e);
                }
            }
        });
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode != REQUEST_PICK_FILE) {
            super.onActivityResult(requestCode, resultCode, data);
            return;
        }
        if (resultCode != RESULT_OK || data == null || data.getData() == null) return;
        final Uri uri = data.getData();
        new Thread(new Runnable() {
            @Override
            public void run() {
                // Nome temporário: só vira definitivo depois que o hub confere
                // o hash (host_adopt_file), para um arquivo errado não apagar
                // a ROM boa escolhida antes.
                File out = new File(getFilesDir(), "escolhido.tmp");
                try (InputStream in = getContentResolver().openInputStream(uri);
                     OutputStream os = new FileOutputStream(out)) {
                    if (in == null) return;
                    byte[] buf = new byte[1 << 16];
                    long total = 0;
                    int n;
                    // ROMs de SNES têm poucos MiB; corta em 64 MiB por segurança.
                    while ((n = in.read(buf)) > 0 && total < (64L << 20)) {
                        os.write(buf, 0, n);
                        total += n;
                    }
                } catch (Exception e) {
                    Log.e(TAG, "falha ao copiar o arquivo escolhido", e);
                    return;
                }
                SDLActivity.onNativeDropFile(out.getAbsolutePath());
            }
        }).start();
    }
}
