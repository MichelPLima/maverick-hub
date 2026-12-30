/*
 * Arquivos e pastas, com caminhos em UTF-8 também no Windows (onde o fopen
 * comum não abre nomes com acento). Sem dependências além da libc e da API
 * do sistema.
 */
#ifndef MMX_CORE_UTIL_FS_H
#define MMX_CORE_UTIL_FS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

FILE *fs_fopen(const char *path, const char *mode);
bool fs_exists(const char *path);
bool fs_is_dir(const char *path);
/* Cria a pasta e as que faltarem antes dela. */
bool fs_mkdirs(const char *path);

/* Chama fn para cada item da pasta (sem "." e ".."), em ordem alfabética.
 * fn devolve false para parar. */
typedef bool (*FsListFn)(const char *name, bool is_dir, void *user);
bool fs_list(const char *dir, FsListFn fn, void *user);

bool fs_rename(const char *from, const char *to);
bool fs_copy_file(const char *from, const char *to);
/* Copia a pasta com tudo o que tem dentro. */
bool fs_copy_tree(const char *from, const char *to);
/* Apaga o arquivo, ou a pasta com tudo dentro. */
bool fs_remove_tree(const char *path);

/* Lê o arquivo inteiro (até max bytes; maior que isso falha). Liberar com
 * free. */
uint8_t *fs_read_all(const char *path, size_t *size, size_t max);
/* O arquivo à vista na memória, só para ler: serve a arquivos grandes lidos aos
 * saltos. Desfazer com fs_unmap. */
const uint8_t *fs_map(const char *path, size_t *size);
void fs_unmap(const uint8_t *data, size_t size);
bool fs_write_all(const char *path, const void *data, size_t size);

/* Último componente do caminho ("a/b/c.ips" -> "c.ips"), sem a barra final. */
void fs_basename(const char *path, char *out, size_t n);
/* Junta pasta e nome com o separador certo. */
void fs_join(char *out, size_t n, const char *dir, const char *name);

#ifdef __cplusplus
}
#endif

#endif
