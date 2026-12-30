/*
 * Mods de um jogo: uma pasta (<dados do usuário>/mods/<jogo>/) em que cada
 * item é um mod.
 *
 *   - Música: uma pasta com faixas MSU-1 (<prefixo>-<n>.pcm), direto nela ou
 *     numa subpasta (como vêm os zips). O prefixo é descoberto pelos nomes.
 *   - Patch (tradução, hack): um arquivo .ips ou .bps, solto na pasta de mods
 *     ou dentro da pasta do mod.
 *
 * Jogos em disco (disc = true) só têm patches, em .ppf ou .xdelta.
 *
 * Uma pasta com faixas e um patch vale pelos dois. O nome de cada mod é o da
 * pasta (ou do arquivo, sem a extensão); o id gravado nas opções é o caminho
 * relativo à pasta de mods.
 */
#ifndef MMX_CORE_MODS_MODS_H
#define MMX_CORE_MODS_MODS_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum ModKind {
  MOD_MUSIC,
  MOD_PATCH,
} ModKind;

typedef struct Mod {
  ModKind kind;
  char id[256];    /* relativo à pasta de mods: "Pacote", "trad.ips", "Pacote/trad.bps" */
  char name[128];  /* para mostrar */
  char path[1024]; /* música: pasta das faixas; patch: o arquivo */
  char prefix[128]; /* música: prefixo das faixas */
  int tracks;       /* música: quantas faixas */
} Mod;

typedef struct ModList {
  Mod *items;
  int count, cap;
} ModList;

/* Lê a pasta de mods (que pode não existir: lista vazia). */
void mods_scan(const char *root, bool disc, ModList *out);
void mods_free(ModList *l);
const Mod *mods_find(const ModList *l, ModKind kind, const char *id);
int mods_count(const ModList *l, ModKind kind);

/* Pasta com faixas MSU-1 (nela ou numa subpasta)? Preenche o caminho da pasta
 * das faixas, o prefixo e a contagem. */
bool mods_find_tracks(const char *dir, char *track_dir, size_t track_dir_n, char *prefix, size_t prefix_n,
                      int *tracks);

typedef enum ModInstall {
  MOD_INSTALL_OK,
  MOD_INSTALL_NOT_MOD, /* nem faixas, nem patch */
  MOD_INSTALL_FAILED,  /* não deu para copiar */
} ModInstall;

/* É algo que mods_install aceita (uma pasta ou um patch)? Confere o conteúdo,
 * não só o nome. */
bool mods_is_candidate(const char *path, bool disc);

/* Instala na pasta de mods: uma pasta (copiada inteira) ou um patch solto.
 * Com move, tenta mover em vez de copiar (arquivos já trazidos pelo app).
 * name_out recebe o nome com que o mod ficou. */
ModInstall mods_install(const char *root, bool disc, const char *path, bool move, char *name_out, size_t name_n);

#ifdef __cplusplus
}
#endif

#endif
