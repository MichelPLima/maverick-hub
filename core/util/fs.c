#include "util/fs.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#define FS_SEP '\\'
#else
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#define FS_SEP '/'
#endif

static bool is_sep(char c) { return c == '/' || c == '\\'; }

#ifdef _WIN32
/* UTF-8 -> UTF-16; devolve NULL se não couber. */
static wchar_t *widen(const char *s, wchar_t *buf, int n) {
  return MultiByteToWideChar(CP_UTF8, 0, s, -1, buf, n) > 0 ? buf : NULL;
}
#define WPATH 4096
#endif

FILE *fs_fopen(const char *path, const char *mode) {
#ifdef _WIN32
  wchar_t wp[WPATH], wm[16];
  if (!widen(path, wp, WPATH) || !widen(mode, wm, 16)) return NULL;
  return _wfopen(wp, wm);
#else
  return fopen(path, mode);
#endif
}

bool fs_exists(const char *path) {
#ifdef _WIN32
  wchar_t wp[WPATH];
  return widen(path, wp, WPATH) && GetFileAttributesW(wp) != INVALID_FILE_ATTRIBUTES;
#else
  struct stat st;
  return stat(path, &st) == 0;
#endif
}

bool fs_is_dir(const char *path) {
#ifdef _WIN32
  wchar_t wp[WPATH];
  if (!widen(path, wp, WPATH)) return false;
  DWORD a = GetFileAttributesW(wp);
  return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
#else
  struct stat st;
  return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

static bool make_dir(const char *path) {
#ifdef _WIN32
  wchar_t wp[WPATH];
  return widen(path, wp, WPATH) && (CreateDirectoryW(wp, NULL) || GetLastError() == ERROR_ALREADY_EXISTS);
#else
  return mkdir(path, 0777) == 0 || errno == EEXIST;
#endif
}

bool fs_mkdirs(const char *path) {
  char buf[2048];
  size_t len = strlen(path);
  if (!len || len >= sizeof(buf)) return false;
  memcpy(buf, path, len + 1);
  while (len > 1 && is_sep(buf[len - 1])) buf[--len] = 0;
  for (size_t i = 1; i < len; i++) {
    if (!is_sep(buf[i])) continue;
    if (i == 2 && buf[1] == ':') continue; /* "C:\" */
    char c = buf[i];
    buf[i] = 0;
    if (!fs_is_dir(buf)) make_dir(buf);
    buf[i] = c;
  }
  return make_dir(buf) && fs_is_dir(buf);
}

typedef struct Entry {
  char *name;
  bool is_dir;
} Entry;

static int cmp_entry(const void *a, const void *b) {
  return strcmp(((const Entry *)a)->name, ((const Entry *)b)->name);
}

static bool push_entry(Entry **v, int *n, int *cap, const char *name, bool is_dir) {
  if (*n == *cap) {
    int nc = *cap ? *cap * 2 : 32;
    Entry *nv = realloc(*v, (size_t)nc * sizeof(Entry));
    if (!nv) return false;
    *v = nv;
    *cap = nc;
  }
  size_t len = strlen(name);
  char *copy = malloc(len + 1);
  if (!copy) return false;
  memcpy(copy, name, len + 1);
  (*v)[*n].name = copy;
  (*v)[*n].is_dir = is_dir;
  (*n)++;
  return true;
}

bool fs_list(const char *dir, FsListFn fn, void *user) {
  Entry *v = NULL;
  int n = 0, cap = 0;
#ifdef _WIN32
  char pattern[2048];
  fs_join(pattern, sizeof(pattern), dir, "*");
  wchar_t wp[WPATH];
  if (!widen(pattern, wp, WPATH)) return false;
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW(wp, &fd);
  if (h == INVALID_HANDLE_VALUE) return false;
  do {
    char name[1024];
    if (!WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, name, sizeof(name), NULL, NULL)) continue;
    if (!strcmp(name, ".") || !strcmp(name, "..")) continue;
    push_entry(&v, &n, &cap, name, (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0);
  } while (FindNextFileW(h, &fd));
  FindClose(h);
#else
  DIR *d = opendir(dir);
  if (!d) return false;
  struct dirent *e;
  while ((e = readdir(d)) != NULL) {
    if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
    char full[2048];
    fs_join(full, sizeof(full), dir, e->d_name);
    push_entry(&v, &n, &cap, e->d_name, fs_is_dir(full));
  }
  closedir(d);
#endif
  if (n) qsort(v, (size_t)n, sizeof(Entry), cmp_entry);
  bool go = true;
  for (int i = 0; i < n; i++) {
    if (go) go = fn(v[i].name, v[i].is_dir, user);
    free(v[i].name);
  }
  free(v);
  return true;
}

bool fs_rename(const char *from, const char *to) {
#ifdef _WIN32
  wchar_t wf[WPATH], wt[WPATH];
  return widen(from, wf, WPATH) && widen(to, wt, WPATH) && MoveFileExW(wf, wt, MOVEFILE_REPLACE_EXISTING);
#else
  return rename(from, to) == 0;
#endif
}

bool fs_copy_file(const char *from, const char *to) {
  FILE *in = fs_fopen(from, "rb");
  if (!in) return false;
  FILE *out = fs_fopen(to, "wb");
  if (!out) {
    fclose(in);
    return false;
  }
  static char buf[1 << 16];
  size_t r;
  bool ok = true;
  while ((r = fread(buf, 1, sizeof(buf), in)) > 0)
    if (fwrite(buf, 1, r, out) != r) {
      ok = false;
      break;
    }
  if (ferror(in)) ok = false;
  fclose(in);
  if (fclose(out) != 0) ok = false;
  return ok;
}

typedef struct CopyCtx {
  const char *from, *to;
  bool ok;
} CopyCtx;

static bool copy_entry(const char *name, bool is_dir, void *user) {
  CopyCtx *c = user;
  char a[2048], b[2048];
  fs_join(a, sizeof(a), c->from, name);
  fs_join(b, sizeof(b), c->to, name);
  if (!(is_dir ? fs_copy_tree(a, b) : fs_copy_file(a, b))) c->ok = false;
  return c->ok;
}

bool fs_copy_tree(const char *from, const char *to) {
  if (!fs_mkdirs(to)) return false;
  CopyCtx c = {from, to, true};
  return fs_list(from, copy_entry, &c) && c.ok;
}

static bool remove_entry(const char *name, bool is_dir, void *user) {
  (void)is_dir;
  char p[2048];
  fs_join(p, sizeof(p), (const char *)user, name);
  fs_remove_tree(p);
  return true;
}

bool fs_remove_tree(const char *path) {
  bool dir = fs_is_dir(path);
  if (dir) fs_list(path, remove_entry, (void *)path);
#ifdef _WIN32
  wchar_t wp[WPATH];
  if (!widen(path, wp, WPATH)) return false;
  return dir ? RemoveDirectoryW(wp) != 0 : DeleteFileW(wp) != 0;
#else
  return dir ? rmdir(path) == 0 : unlink(path) == 0;
#endif
}

const uint8_t *fs_map(const char *path, size_t *size) {
  const uint8_t *data = NULL;
#ifdef _WIN32
  wchar_t wp[WPATH];
  if (!widen(path, wp, WPATH)) return NULL;
  HANDLE f = CreateFileW(wp, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
  if (f == INVALID_HANDLE_VALUE) return NULL;
  LARGE_INTEGER n;
  if (GetFileSizeEx(f, &n) && n.QuadPart > 0 && (uint64_t)n.QuadPart <= SIZE_MAX) {
    HANDLE m = CreateFileMappingW(f, NULL, PAGE_READONLY, 0, 0, NULL);
    if (m) {
      data = (const uint8_t *)MapViewOfFile(m, FILE_MAP_READ, 0, 0, 0);
      CloseHandle(m); /* a vista segura o arquivo */
    }
    *size = (size_t)n.QuadPart;
  }
  CloseHandle(f);
#else
  int f = open(path, O_RDONLY);
  if (f < 0) return NULL;
  struct stat st;
  if (fstat(f, &st) == 0 && st.st_size > 0) {
    void *p = mmap(NULL, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, f, 0);
    if (p != MAP_FAILED) data = (const uint8_t *)p;
    *size = (size_t)st.st_size;
  }
  close(f);
#endif
  return data;
}

void fs_unmap(const uint8_t *data, size_t size) {
  if (!data) return;
#ifdef _WIN32
  (void)size;
  UnmapViewOfFile(data);
#else
  munmap((void *)(uintptr_t)data, size);
#endif
}

uint8_t *fs_read_all(const char *path, size_t *size, size_t max) {
  FILE *f = fs_fopen(path, "rb");
  if (!f) return NULL;
  uint8_t *data = NULL;
  size_t len = 0, cap = 0;
  for (;;) {
    if (len == cap) {
      size_t nc = cap ? cap * 2 : 1 << 16;
      if (nc > max + 1) nc = max + 1;
      if (nc <= cap) { /* passou do limite */
        free(data);
        fclose(f);
        return NULL;
      }
      uint8_t *nd = realloc(data, nc);
      if (!nd) {
        free(data);
        fclose(f);
        return NULL;
      }
      data = nd;
      cap = nc;
    }
    size_t r = fread(data + len, 1, cap - len, f);
    len += r;
    if (r == 0) break;
  }
  bool bad = ferror(f) != 0 || len > max;
  fclose(f);
  if (bad) {
    free(data);
    return NULL;
  }
  *size = len;
  return data;
}

bool fs_write_all(const char *path, const void *data, size_t size) {
  FILE *f = fs_fopen(path, "wb");
  if (!f) return false;
  bool ok = fwrite(data, 1, size, f) == size;
  if (fclose(f) != 0) ok = false;
  return ok;
}

void fs_basename(const char *path, char *out, size_t n) {
  size_t len = strlen(path);
  while (len > 0 && is_sep(path[len - 1])) len--;
  size_t start = len;
  while (start > 0 && !is_sep(path[start - 1])) start--;
  size_t k = len - start;
  if (k >= n) k = n - 1;
  memcpy(out, path + start, k);
  out[k] = 0;
}

void fs_join(char *out, size_t n, const char *dir, const char *name) {
  size_t len = strlen(dir);
  if (len && is_sep(dir[len - 1])) snprintf(out, n, "%s%s", dir, name);
  else snprintf(out, n, "%s%c%s", dir, FS_SEP, name);
}
