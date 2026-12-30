package org.maverickhub.app;

import android.content.Intent;
import android.database.Cursor;
import android.net.Uri;
import android.os.Process;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.util.Log;
import android.view.KeyEvent;
import android.widget.Toast;

import org.libsdl.app.SDLActivity;

import java.io.BufferedInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

/**
 * Atividade do hub: o SDLActivity com a escolha de arquivo do sistema.
 *
 * O código nativo (core/host, host_request_file) chama pickFile(); o arquivo
 * escolhido é copiado para a pasta interna do app e entregue ao jogo como um
 * arquivo solto (SDL_DROPFILE), o mesmo caminho do arrastar e soltar do
 * desktop. O hub confere o hash antes de usar.
 *
 * Mods (core/mods): um .zip é extraído para <pasta externa>/import/<nome>, e
 * um patch (.ips, .bps, .ppf, .xdelta) vai para lá com o nome original. O código nativo
 * reconhece a pasta ou o patch e o move para a pasta de mods do jogo.
 *
 * Pasta de mod (pickFolder, ACTION_OPEN_DOCUMENT_TREE): os arquivos de mod
 * dela e das subpastas (as extensões de MOD_EXTENSIONS) são copiados para
 * <pasta externa>/import/<nome da pasta> e seguem o mesmo caminho do zip.
 */
public class HubActivity extends SDLActivity {
    private static final String TAG = "maverick-hub";
    private static final int REQUEST_PICK_FILE = 4201;
    private static final int REQUEST_PICK_FOLDER = 4202;
    /** Arquivos copiados de uma pasta de mod; o resto (ROM, textos) fica. */
    private static final String[] MOD_EXTENSIONS = { ".pcm", ".msu", ".ips", ".bps", ".ppf", ".xdelta", ".xdelta3" };
    /** ROMs de SNES têm poucos MiB; a imagem de um CD, até uns 900. */
    private static final long ROM_LIMIT = 1L << 30;
    /** Limite da cópia de uma pasta, como no zip: pacotes MSU-1 passam de 1 GiB. */
    private static final long FOLDER_LIMIT = 4L << 30;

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
     * O Android guarda o processo depois que a atividade fecha, e a abertura
     * seguinte rodaria o main nativo de novo com as variáveis da vez anterior:
     * o app fechava na hora. Ao fechar de verdade, o processo acaba junto (o
     * super espera o main terminar, com tudo já gravado).
     */
    @Override
    protected void onDestroy() {
        boolean closing = isFinishing();
        super.onDestroy();
        if (closing) Process.killProcess(Process.myPid());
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

    /** Chamado do código nativo (qualquer thread): escolha de uma pasta de mod. */
    public static void pickFolder() {
        final SDLActivity activity = (SDLActivity) mSingleton;
        if (activity == null) return;
        activity.runOnUiThread(new Runnable() {
            @Override
            public void run() {
                Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
                try {
                    activity.startActivityForResult(intent, REQUEST_PICK_FOLDER);
                } catch (Exception e) {
                    Log.e(TAG, "sem seletor de pastas", e);
                }
            }
        });
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        if (requestCode == REQUEST_PICK_FOLDER) {
            if (resultCode == RESULT_OK && data != null && data.getData() != null) importFolder(data.getData());
            return;
        }
        if (requestCode != REQUEST_PICK_FILE) {
            super.onActivityResult(requestCode, resultCode, data);
            return;
        }
        if (resultCode != RESULT_OK || data == null || data.getData() == null) return;
        final Uri uri = data.getData();
        new Thread(new Runnable() {
            @Override
            public void run() {
                String name = displayName(uri);
                try (InputStream raw = getContentResolver().openInputStream(uri)) {
                    if (raw == null) return;
                    BufferedInputStream in = new BufferedInputStream(raw, 1 << 16);
                    in.mark(16);
                    byte[] head = new byte[5];
                    int got = 0, n;
                    while (got < head.length && (n = in.read(head, got, head.length - got)) > 0) got += n;
                    in.reset();
                    File dropped;
                    String kind = new String(head, 0, got, "US-ASCII");
                    if (name != null && name.toLowerCase(java.util.Locale.ROOT).endsWith(".cue")) {
                        // O .cue só aponta para o .bin, e daqui não se chega a ele.
                        toast(msg("Escolha o arquivo .bin do disco, não o .cue.",
                                "Choose the disc's .bin file, not the .cue.",
                                "Elige el archivo .bin del disco, no el .cue."));
                        return;
                    }
                    if (got >= 4 && head[0] == 'P' && head[1] == 'K' && head[2] == 3 && head[3] == 4) {
                        toast(msg("Extraindo o mod...", "Extracting the mod...", "Extrayendo el mod..."));
                        dropped = new File(importRoot(), safeName(stem(name), "mod"));
                        extractZip(in, dropped);
                    } else if (kind.equals("PATCH") || kind.startsWith("BPS1") || kind.matches("PPF[123]0")
                            || got >= 3 && (head[0] & 0xFF) == 0xD6 && (head[1] & 0xFF) == 0xC3
                                    && (head[2] & 0xFF) == 0xC4) { // xdelta: "VCD" com o bit 7 ligado
                        dropped = new File(importRoot(), safeName(name, "mod.ips"));
                        copy(in, dropped, 256L << 20);
                    } else {
                        // ROM. Nome temporário: só vira definitivo depois que
                        // o hub confere o hash (host_adopt_file), para um
                        // arquivo errado não apagar a ROM boa escolhida antes.
                        dropped = new File(getFilesDir(), "escolhido.tmp");
                        long size = fileSize(uri);
                        copy(in, dropped, ROM_LIMIT, size > (16 << 20) ? new DiscProgress(size) : null);
                    }
                    SDLActivity.onNativeDropFile(dropped.getAbsolutePath());
                } catch (Exception e) {
                    Log.e(TAG, "falha ao trazer o arquivo escolhido", e);
                    toast(msg("Não foi possível ler o arquivo.", "Could not read the file.", "No se pudo leer el archivo."));
                }
            }
        }).start();
    }

    /** Copia os arquivos de mod da pasta escolhida e a entrega ao código nativo. */
    private void importFolder(final Uri tree) {
        new Thread(new Runnable() {
            @Override
            public void run() {
                try {
                    String rootId = DocumentsContract.getTreeDocumentId(tree);
                    String name = documentName(tree, rootId);
                    toast(msg("Copiando o mod...", "Copying the mod...", "Copiando el mod..."));
                    File dropped = new File(importRoot(), safeName(name, "mod"));
                    dropped.mkdirs();
                    long[] total = { 0 };
                    copyTree(tree, rootId, dropped, 0, total);
                    SDLActivity.onNativeDropFile(dropped.getAbsolutePath());
                } catch (Exception e) {
                    Log.e(TAG, "falha ao copiar a pasta escolhida", e);
                    toast(msg("Não foi possível ler a pasta.", "Could not read the folder.",
                            "No se pudo leer la carpeta."));
                }
            }
        }).start();
    }

    private String documentName(Uri tree, String docId) {
        Uri doc = DocumentsContract.buildDocumentUriUsingTree(tree, docId);
        try (Cursor c = getContentResolver().query(doc,
                new String[] { DocumentsContract.Document.COLUMN_DISPLAY_NAME }, null, null, null)) {
            if (c != null && c.moveToFirst()) return c.getString(0);
        } catch (Exception e) {
            Log.w(TAG, "sem nome para " + doc, e);
        }
        return null;
    }

    /** Copia os arquivos de mod de docId (e de até 3 níveis de subpastas) para dir. */
    private void copyTree(Uri tree, String docId, File dir, int depth, long[] total) throws IOException {
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(tree, docId);
        String[] cols = { DocumentsContract.Document.COLUMN_DOCUMENT_ID,
                DocumentsContract.Document.COLUMN_DISPLAY_NAME, DocumentsContract.Document.COLUMN_MIME_TYPE };
        try (Cursor c = getContentResolver().query(children, cols, null, null, null)) {
            if (c == null) return;
            while (c.moveToNext()) {
                String id = c.getString(0), name = c.getString(1), mime = c.getString(2);
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    if (depth < 3) copyTree(tree, id, new File(dir, safeName(name, "pasta")), depth + 1, total);
                    continue;
                }
                if (!isModFile(name)) continue;
                File out = new File(dir, safeName(name, "arquivo"));
                File parent = out.getParentFile();
                if (parent != null) parent.mkdirs();
                Uri doc = DocumentsContract.buildDocumentUriUsingTree(tree, id);
                try (InputStream in = getContentResolver().openInputStream(doc)) {
                    if (in == null) continue;
                    total[0] += copy(in, out, FOLDER_LIMIT - total[0]);
                }
            }
        }
    }

    private static boolean isModFile(String name) {
        if (name == null) return false;
        String lower = name.toLowerCase(java.util.Locale.ROOT);
        for (String ext : MOD_EXTENSIONS) if (lower.endsWith(ext)) return true;
        return false;
    }

    /** Texto no idioma do sistema (o hub usa o mesmo, a menos que o usuário escolha outro). */
    private static String msg(String pt, String en, String es) {
        String lang = java.util.Locale.getDefault().getLanguage();
        if (lang.equals("pt")) return pt;
        if (lang.equals("es")) return es;
        return en;
    }

    private void toast(final String msg) {
        runOnUiThread(new Runnable() {
            @Override
            public void run() {
                Toast.makeText(HubActivity.this, msg, Toast.LENGTH_SHORT).show();
            }
        });
    }

    /** Quem acompanha uma cópia. */
    private interface Progress {
        void at(long total);
    }

    /** Aviso com a porcentagem, renovado até a cópia do disco acabar (leva dezenas de segundos). */
    private class DiscProgress implements Progress {
        private final long size;
        private long last;
        private Toast shown;

        DiscProgress(long size) {
            this.size = size;
        }

        @Override
        public void at(long total) {
            long now = System.nanoTime();
            final boolean done = total >= size;
            if (!done && last != 0 && now - last < 1000000000L) return;
            last = now;
            // Depois da cópia o hub ainda lê o disco inteiro para conferir.
            final String text = done ? msg("Conferindo o disco...", "Checking the disc...", "Comprobando el disco...")
                    : msg("Copiando o disco: ", "Copying the disc: ", "Copiando el disco: ") + total * 100 / size + "%";
            runOnUiThread(new Runnable() {
                @Override
                public void run() {
                    // O mesmo aviso de novo: o sistema troca o texto no lugar.
                    if (shown == null) shown = Toast.makeText(HubActivity.this, text, Toast.LENGTH_SHORT);
                    else shown.setText(text);
                    shown.show();
                }
            });
        }
    }

    /** Tamanho em bytes, ou 0 quando quem guarda o arquivo não diz. */
    private long fileSize(Uri uri) {
        try (Cursor c = getContentResolver().query(uri, new String[] { OpenableColumns.SIZE }, null, null, null)) {
            if (c != null && c.moveToFirst() && !c.isNull(0)) return c.getLong(0);
        } catch (Exception e) {
            Log.w(TAG, "sem tamanho para " + uri, e);
        }
        return 0;
    }

    private String displayName(Uri uri) {
        try (Cursor c = getContentResolver().query(uri, new String[] { OpenableColumns.DISPLAY_NAME },
                null, null, null)) {
            if (c != null && c.moveToFirst()) return c.getString(0);
        } catch (Exception e) {
            Log.w(TAG, "sem nome para " + uri, e);
        }
        return null;
    }

    private static String stem(String name) {
        if (name == null) return null;
        int dot = name.lastIndexOf('.');
        return dot > 0 ? name.substring(0, dot) : name;
    }

    /** Nome de arquivo sem separadores nem caracteres estranhos. */
    private static String safeName(String name, String fallback) {
        if (name == null) return fallback;
        String s = name.replaceAll("[/\\\\:*?\"<>|\\u0000-\\u001f]", "_").trim();
        if (s.isEmpty() || s.startsWith(".")) return fallback;
        return s;
    }

    /** Pasta de importação, vazia (o código nativo a apaga depois de mover). */
    private File importRoot() {
        File root = new File(getExternalFilesDir(null), "import");
        deleteTree(root);
        root.mkdirs();
        return root;
    }

    private static void deleteTree(File f) {
        File[] kids = f.listFiles();
        if (kids != null) for (File k : kids) deleteTree(k);
        f.delete();
    }

    /** Copia até limit bytes; devolve quantos copiou. */
    private static long copy(InputStream in, File out, long limit) throws IOException {
        return copy(in, out, limit, null);
    }

    private static long copy(InputStream in, File out, long limit, Progress progress) throws IOException {
        try (OutputStream os = new FileOutputStream(out)) {
            byte[] buf = new byte[1 << 16];
            long total = 0;
            int n;
            while ((n = in.read(buf)) > 0) {
                total += n;
                if (total > limit) throw new IOException("arquivo grande demais");
                os.write(buf, 0, n);
                if (progress != null) progress.at(total);
            }
            return total;
        }
    }

    /** Extrai o zip em dir, recusando caminhos que saiam dela. Pacotes MSU-1
     * passam de 1 GiB: o limite é 4 GiB. */
    private static void extractZip(InputStream in, File dir) throws IOException {
        dir.mkdirs();
        String root = dir.getCanonicalPath() + File.separator;
        long total = 0;
        try (ZipInputStream zip = new ZipInputStream(in)) {
            ZipEntry e;
            byte[] buf = new byte[1 << 16];
            while ((e = zip.getNextEntry()) != null) {
                File out = new File(dir, e.getName());
                if (!out.getCanonicalPath().startsWith(root)) throw new IOException("caminho inválido no zip");
                if (e.isDirectory()) {
                    out.mkdirs();
                    continue;
                }
                File parent = out.getParentFile();
                if (parent != null) parent.mkdirs();
                try (OutputStream os = new FileOutputStream(out)) {
                    int n;
                    while ((n = zip.read(buf)) > 0) {
                        total += n;
                        if (total > (4L << 30)) throw new IOException("zip grande demais");
                        os.write(buf, 0, n);
                    }
                }
            }
        }
    }
}
