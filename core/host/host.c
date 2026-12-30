/* Host do hub: ver host.h. */
#include "host.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input/touch.h"
#include "video/gl.h"

#ifdef __ANDROID__
#include <jni.h>
#endif

static struct {
  bool headless;
  SDL_Window *win;
  SDL_GLContext gl;
  bool fullscreen;
  bool vsync_paced; /* troca de buffers presa a ~60 Hz */
  bool vsync;
  int hz;           /* taxa da tela (0 = desconhecida) */
  Uint64 next_tick;
  char pref[1024];
  char dropped[1024];
} H;

static void *get_proc(const char *name) { return SDL_GL_GetProcAddress(name); }

bool host_init(const HostConfig *cfg) {
  char pref_keep[sizeof(H.pref)];
  memcpy(pref_keep, H.pref, sizeof(pref_keep));
  memset(&H, 0, sizeof(H));
  memcpy(H.pref, pref_keep, sizeof(pref_keep));
  H.headless = cfg->headless;
  host_pref_path();
  if (H.headless) return SDL_WasInit(SDL_INIT_TIMER) || SDL_InitSubSystem(SDL_INIT_TIMER) == 0;

  if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_TIMER) != 0) {
    fprintf(stderr, "host: SDL_Init: %s\n", SDL_GetError());
    return false;
  }
#ifdef __ANDROID__
  /* Sempre deitado e em tela cheia (sem barras do sistema). */
  SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
#else
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
#endif
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);

  Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI;
  bool fullscreen = cfg->fullscreen;
#ifdef __ANDROID__
  fullscreen = true;
#endif
  if (fullscreen) flags |= SDL_WINDOW_FULLSCREEN_DESKTOP;
  H.win = SDL_CreateWindow(cfg->title, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                           cfg->window_w > 0 ? cfg->window_w : 1024,
                           cfg->window_h > 0 ? cfg->window_h : 768, flags);
  if (!H.win) {
    fprintf(stderr, "host: SDL_CreateWindow: %s\n", SDL_GetError());
    return false;
  }
  H.fullscreen = fullscreen;
  H.gl = SDL_GL_CreateContext(H.win);
  if (!H.gl) {
    fprintf(stderr, "host: sem contexto OpenGL 3.3: %s\n", SDL_GetError());
    return false;
  }
  SDL_GL_MakeCurrent(H.win, H.gl);
  if (!gl_load(get_proc)) return false;
  /* Com vsync num monitor de ~60 Hz, a troca de buffers dá o ritmo (o jogo
   * roda a 60,1 Hz; o controle de taxa do áudio absorve a diferença). Em
   * outras taxas, o relógio do host_wait_frame manda e o vsync só evita rasgos. */
  bool vsync = cfg->vsync && SDL_GL_SetSwapInterval(1) == 0;
  if (!cfg->vsync) SDL_GL_SetSwapInterval(0);
  SDL_DisplayMode mode;
  int hz = SDL_GetWindowDisplayMode(H.win, &mode) == 0 ? mode.refresh_rate : 0;
  H.vsync_paced = vsync && hz >= 59 && hz <= 61;
  H.vsync = vsync;
  H.hz = hz;
  fprintf(stderr, "host: tela a %d Hz, vsync %s, ritmo por %s\n", hz, vsync ? "ligado" : "desligado",
          H.vsync_paced ? "vsync" : "relógio");
  return true;
}

void host_shutdown(void) {
  if (H.gl) SDL_GL_DeleteContext(H.gl);
  if (H.win) SDL_DestroyWindow(H.win);
  H.gl = NULL;
  H.win = NULL;
}

bool host_is_headless(void) { return H.headless; }

bool host_is_gles(void) {
#ifdef __ANDROID__
  return true;
#else
  return false;
#endif
}

/* Testes: MMX_ACTIONS="N:nome,..." faz a N-ésima chamada de host_poll devolver
 * uma ação de menu, como se a tecla tivesse sido apertada. "tecla.Nome" (nome
 * da SDL) aperta e solta uma tecla de verdade. */
static int test_actions(InputAction *actions, int max) {
  static const struct {
    const char *name;
    InputAction action;
  } k_names[] = {{"up", INPUT_ACTION_UP}, {"down", INPUT_ACTION_DOWN}, {"left", INPUT_ACTION_LEFT},
                 {"right", INPUT_ACTION_RIGHT}, {"accept", INPUT_ACTION_ACCEPT}, {"back", INPUT_ACTION_BACK},
                 {"menu", INPUT_ACTION_MENU}, {"options", INPUT_ACTION_OPTIONS}, {"profile", INPUT_ACTION_PROFILE},
                 {"save", INPUT_ACTION_SAVE_STATE}, {"load", INPUT_ACTION_LOAD_STATE}, {"quit", INPUT_ACTION_QUIT}};
  static const char *spec;
  static long calls;
  if (!calls++) spec = getenv("MMX_ACTIONS");
  int n = 0;
  for (const char *s = spec; s && *s && n < max;) {
    char *end;
    long at = strtol(s, &end, 10);
    size_t len = *end == ':' ? strcspn(end + 1, ",") : 0;
    if (at == calls && len > 6 && strncmp(end + 1, "tecla.", 6) == 0) {
      char key[32];
      snprintf(key, sizeof(key), "%.*s", (int)(len - 6), end + 7);
      SDL_Event e;
      memset(&e, 0, sizeof(e));
      e.key.keysym.scancode = SDL_GetScancodeFromName(key);
      e.key.keysym.sym = SDL_GetKeyFromScancode(e.key.keysym.scancode);
      e.type = SDL_KEYDOWN;
      e.key.state = SDL_PRESSED;
      SDL_PushEvent(&e);
      e.type = SDL_KEYUP;
      e.key.state = SDL_RELEASED;
      SDL_PushEvent(&e);
    }
    if (at == calls && len)
      for (size_t i = 0; i < sizeof(k_names) / sizeof(k_names[0]) && n < max; i++)
        if (strlen(k_names[i].name) == len && strncmp(k_names[i].name, end + 1, len) == 0) actions[n++] = k_names[i].action;
    s = strchr(s, ',');
    if (s) s++;
  }
  return n;
}

int host_poll(InputAction *actions, int max) {
  int n = test_actions(actions, max);
  SDL_Event e;
  while (SDL_PollEvent(&e)) {
    if (e.type == SDL_DROPFILE) {
      snprintf(H.dropped, sizeof(H.dropped), "%s", e.drop.file);
      SDL_free(e.drop.file);
      if (n < max) actions[n++] = INPUT_ACTION_DROP_FILE;
      continue;
    }
    int fw = 0, fh = 0;
    if (H.win) SDL_GL_GetDrawableSize(H.win, &fw, &fh);
    InputAction a = INPUT_ACTION_NONE;
    if (touch_handle_event(&e, fw, fh, &a)) {
      if (a != INPUT_ACTION_NONE && n < max) actions[n++] = a;
      continue;
    }
    a = hub_input_handle_event(&e);
    if (a != INPUT_ACTION_NONE && n < max) actions[n++] = a;
  }
  return n;
}

void host_drawable_size(int *w, int *h) {
  if (!H.win) {
    *w = *h = 0;
    return;
  }
  SDL_GL_GetDrawableSize(H.win, w, h);
}

void host_present(void) {
  if (H.win) SDL_GL_SwapWindow(H.win);
}

void host_set_fullscreen(bool on) {
  if (!H.win) return;
  SDL_SetWindowFullscreen(H.win, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0);
  H.fullscreen = on;
}

bool host_is_fullscreen(void) { return H.fullscreen; }

void host_set_window_size(int w, int h) {
  if (!H.win || H.fullscreen || w <= 0 || h <= 0) return;
  SDL_SetWindowSize(H.win, w, h);
  SDL_SetWindowPosition(H.win, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
}

int host_display_hz(void) { return H.hz; }
bool host_vsync(void) { return H.vsync; }

int host_vsync_multiple(double hz) {
  if (H.headless || !H.vsync || H.hz <= 0 || hz <= 0) return 0;
  int k = (int)((double)H.hz / hz + 0.5);
  if (k < 1) return 0;
  double err = (double)H.hz - hz * k;
  if (err < 0) err = -err;
  return err <= hz * k * 0.02 ? k : 0;
}

void host_wait_frame(double hz) {
  if (H.headless) return;
  /* Com vsync numa tela da mesma taxa, a troca de buffers já dá o ritmo. */
  if (H.vsync && H.hz > 0 && (double)H.hz > hz * 0.98 && (double)H.hz < hz * 1.02) return;
  Uint64 freq = SDL_GetPerformanceFrequency();
  Uint64 period = (Uint64)((double)freq / hz);
  Uint64 now = SDL_GetPerformanceCounter();
  if (!H.next_tick || now > H.next_tick + period * 4) H.next_tick = now; /* atrasou demais: recomeça */
  H.next_tick += period;
  for (;;) {
    now = SDL_GetPerformanceCounter();
    if (now >= H.next_tick) break;
    double ms = (double)(H.next_tick - now) * 1000.0 / (double)freq;
    if (ms > 2.0) SDL_Delay((Uint32)(ms - 1.5));
  }
}

bool host_open_folder(const char *path) {
#ifdef __ANDROID__
  (void)path;
  return false;
#else
  char url[2100] = "file:///";
  size_t n = strlen(url);
  for (const char *c = path[0] == '/' ? path + 1 : path; *c && n < sizeof(url) - 1; c++)
    url[n++] = *c == '\\' ? '/' : *c;
  url[n] = 0;
  return SDL_OpenURL(url) == 0;
#endif
}

const char *host_pref_path(void) {
  if (H.pref[0]) return H.pref;
#ifdef __ANDROID__
  /* No Android, a pasta externa do app (Android/data/<pacote>/files) dá para
   * abrir pelo USB: é onde ficam o MSU-1 e as capturas. */
  const char *ext = SDL_AndroidGetExternalStorageState() ? SDL_AndroidGetExternalStoragePath() : NULL;
  if (ext && ext[0]) {
    snprintf(H.pref, sizeof(H.pref), "%s/", ext);
    return H.pref;
  }
#endif
  char *pref = SDL_GetPrefPath("", "maverick-hub");
  if (pref) {
    snprintf(H.pref, sizeof(H.pref), "%s", pref);
    SDL_free(pref);
  }
  return H.pref;
}

#ifdef __ANDROID__
#include <android/log.h>
#include <pthread.h>
#include <unistd.h>

static int s_log_pipe[2];

static void *log_thread(void *arg) {
  (void)arg;
  char buf[1024];
  size_t len = 0;
  for (;;) {
    ssize_t n = read(s_log_pipe[0], buf + len, sizeof(buf) - 1 - len);
    if (n <= 0) break;
    len += (size_t)n;
    /* Uma linha do log por linha escrita. */
    char *start = buf;
    char *nl;
    while ((nl = memchr(start, '\n', len - (size_t)(start - buf))) != NULL) {
      *nl = 0;
      __android_log_write(ANDROID_LOG_INFO, "maverick-hub", start);
      start = nl + 1;
    }
    len -= (size_t)(start - buf);
    memmove(buf, start, len);
    if (len == sizeof(buf) - 1) {
      buf[len] = 0;
      __android_log_write(ANDROID_LOG_INFO, "maverick-hub", buf);
      len = 0;
    }
  }
  return NULL;
}
#endif

void host_log_to_system(void) {
#ifdef __ANDROID__
  static bool done;
  if (done || pipe(s_log_pipe) != 0) return;
  done = true;
  setvbuf(stdout, NULL, _IOLBF, 0);
  setvbuf(stderr, NULL, _IOLBF, 0);
  dup2(s_log_pipe[1], 1);
  dup2(s_log_pipe[1], 2);
  pthread_t t;
  if (pthread_create(&t, NULL, log_thread, NULL) == 0) pthread_detach(t);
#endif
}

const char *host_dropped_file(void) { return H.dropped; }

#ifdef __ANDROID__
/* Tamanho da pasta de path quando ele é a cópia do seletor (HubActivity); 0: outro arquivo. */
static size_t picked_dir(const char *path) {
  const char *tmp = "/escolhido.tmp";
  size_t n = strlen(path), t = strlen(tmp);
  return n > t && strcmp(path + n - t, tmp) == 0 ? n - t + 1 : 0;
}
#endif

void host_discard_file(const char *path) {
#ifdef __ANDROID__
  if (picked_dir(path)) remove(path);
#else
  (void)path;
#endif
}

const char *host_adopt_file(const char *path, const char *name) {
#ifndef __ANDROID__
  (void)name;
  return path;
#else
  static char adopted[1024];
  size_t dir = picked_dir(path);
  if (!dir) return path;
  snprintf(adopted, sizeof(adopted), "%.*s%s", (int)dir, path, name);
  remove(adopted);
  if (rename(path, adopted) != 0) return path;
  return adopted;
#endif
}

#ifdef __ANDROID__
/* Chama o método estático HubActivity.<method>(), sem argumentos. */
static bool call_hub_activity(const char *method) {
  JNIEnv *env = (JNIEnv *)SDL_AndroidGetJNIEnv();
  if (!env) return false;
  jclass cls = (*env)->FindClass(env, "org/maverickhub/app/HubActivity");
  if (!cls) {
    (*env)->ExceptionClear(env);
    /* FindClass numa thread nativa usa o class loader do sistema; o da
     * activity acha as classes do app. */
    jobject act = (jobject)SDL_AndroidGetActivity();
    if (!act) return false;
    jclass act_cls = (*env)->GetObjectClass(env, act);
    jmethodID get_loader = (*env)->GetMethodID(env, act_cls, "getClassLoader", "()Ljava/lang/ClassLoader;");
    jobject loader = (*env)->CallObjectMethod(env, act, get_loader);
    jclass loader_cls = (*env)->FindClass(env, "java/lang/ClassLoader");
    jmethodID load = (*env)->GetMethodID(env, loader_cls, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
    jstring name = (*env)->NewStringUTF(env, "org.maverickhub.app.HubActivity");
    cls = (jclass)(*env)->CallObjectMethod(env, loader, load, name);
    (*env)->DeleteLocalRef(env, name);
    (*env)->DeleteLocalRef(env, loader_cls);
    (*env)->DeleteLocalRef(env, loader);
    (*env)->DeleteLocalRef(env, act_cls);
    (*env)->DeleteLocalRef(env, act);
    if ((*env)->ExceptionCheck(env) || !cls) {
      (*env)->ExceptionClear(env);
      return false;
    }
  }
  jmethodID pick = (*env)->GetStaticMethodID(env, cls, method, "()V");
  if (!pick) {
    (*env)->ExceptionClear(env);
    (*env)->DeleteLocalRef(env, cls);
    return false;
  }
  (*env)->CallStaticVoidMethod(env, cls, pick);
  bool ok = !(*env)->ExceptionCheck(env);
  if (!ok) (*env)->ExceptionClear(env);
  (*env)->DeleteLocalRef(env, cls);
  return ok;
}
#endif

static SDL_atomic_t s_fetching;
bool host_fetching(void) { return SDL_AtomicGet(&s_fetching) != 0; }
#ifdef __ANDROID__
JNIEXPORT void JNICALL Java_org_maverickhub_app_HubActivity_nativeFetching(JNIEnv *env, jclass cls, jboolean on) {
  (void)env;
  (void)cls;
  SDL_AtomicSet(&s_fetching, on ? 1 : 0);
}
#endif

bool host_request_file(void) {
#ifdef __ANDROID__
  /* HubActivity.pickFile() abre o ACTION_OPEN_DOCUMENT, copia o arquivo para
   * a pasta do app e o entrega como SDL_DROPFILE. */
  return call_hub_activity("pickFile");
#else
  return false;
#endif
}

bool host_request_folder(void) {
#ifdef __ANDROID__
  /* HubActivity.pickFolder() abre o ACTION_OPEN_DOCUMENT_TREE, copia os
   * arquivos de mod da pasta para a pasta do app e a entrega como
   * SDL_DROPFILE. */
  return call_hub_activity("pickFolder");
#else
  return false;
#endif
}
