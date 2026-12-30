/* Entrada do hub: ver input.h. */
#include "input.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>

#include "touch.h"
#include "ui/i18n.h"

const char *const snes_button_names[SNES_BUTTON_COUNT] = {"B",    "Y",     "SELECT", "START",
                                                          "UP",   "DOWN",  "LEFT",   "RIGHT",
                                                          "A",    "X",     "L",      "R"};

static const char *const k_default_keys[INPUT_BIND_COUNT] = {
    "Z", "A", "Right Shift", "Return", "Up", "Down", "Left", "Right", "X", "S", "Q", "W", "R", "D", "F"};

static const char *const k_default_pad[INPUT_BIND_COUNT] = {
    "a", "x", "back", "start", "dpup", "dpdown", "dpleft", "dpright", "b", "y", "leftshoulder",
    "rightshoulder", "lefttrigger", "lefttrigger", "righttrigger"};

#define AXIS_DEADZONE 12000
#define TRIGGER_ON 12000
#define MAX_PADS 4

/* Botão do controle: SDL_GameControllerButton, ou um dos gatilhos. */
#define PAD_TRIGGER(axis) (100 + (axis))

typedef enum { CAPTURE_OFF, CAPTURE_KEY, CAPTURE_PAD } Capture;

static struct {
  SDL_Scancode key[INPUT_BIND_COUNT];
  int pad[INPUT_BIND_COUNT];
  SDL_GameController *pads[MAX_PADS];
  int axis_dir[MAX_PADS][2]; /* direção do analógico já anunciada aos menus */
  bool pad_last;              /* o último aperto foi num controle (dicas) */
  Capture capture;
  char captured[48];
  SDL_Haptic *haptic; /* Android: o motor do aparelho ou do controle embutido */
  int haptic_state;   /* 0 = ainda não tentou, 1 = aberto, -1 = não há */
} I;

static int pad_from_name(const char *name) {
  SDL_GameControllerAxis axis = SDL_GameControllerGetAxisFromString(name);
  if (axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT || axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) return PAD_TRIGGER(axis);
  SDL_GameControllerButton b = SDL_GameControllerGetButtonFromString(name);
  return b == SDL_CONTROLLER_BUTTON_INVALID ? -1 : (int)b;
}

static const char *pad_name(int v) {
  const char *s = v >= 100 ? SDL_GameControllerGetStringForAxis((SDL_GameControllerAxis)(v - 100))
                           : SDL_GameControllerGetStringForButton((SDL_GameControllerButton)v);
  return s ? s : "";
}

static bool pad_down(SDL_GameController *gc, int v) {
  if (v >= 100) return SDL_GameControllerGetAxis(gc, (SDL_GameControllerAxis)(v - 100)) > TRIGGER_ON;
  return SDL_GameControllerGetButton(gc, (SDL_GameControllerButton)v) != 0;
}

bool hub_input_pad_used(void) { return I.pad_last; }

static const char *bind_name(int b) {
  static const char *const k_extra[] = {"REWIND", "L2", "R2"};
  return b < SNES_BUTTON_COUNT ? snes_button_names[b] : k_extra[b - SNES_BUTTON_COUNT];
}

void hub_input_bind_key(int bind, bool pad, char *key, int n) {
  snprintf(key, (size_t)n, "input.%s.%s", pad ? "pad" : "kb", bind_name(bind));
}

void hub_input_load_bindings(const Options *o) {
  for (int b = 0; b < INPUT_BIND_COUNT; b++) {
    char key[64];
    hub_input_bind_key(b, false, key, sizeof(key));
    const char *name = options_get(o, key, k_default_keys[b]);
    I.key[b] = SDL_GetScancodeFromName(name);
    if (I.key[b] == SDL_SCANCODE_UNKNOWN) {
      fprintf(stderr, "input: tecla desconhecida '%s' em %s; usando o padrão\n", name, key);
      I.key[b] = SDL_GetScancodeFromName(k_default_keys[b]);
    }
    hub_input_bind_key(b, true, key, sizeof(key));
    name = options_get(o, key, k_default_pad[b]);
    I.pad[b] = pad_from_name(name);
    if (I.pad[b] < 0) {
      fprintf(stderr, "input: botão desconhecido '%s' em %s; usando o padrão\n", name, key);
      I.pad[b] = pad_from_name(k_default_pad[b]);
    }
  }
}

void hub_input_init(const Options *o) {
  memset(&I, 0, sizeof(I));
  hub_input_load_bindings(o);
}

const char *hub_input_bind_value(int bind, bool pad) {
  return pad ? pad_name(I.pad[bind]) : SDL_GetScancodeName(I.key[bind]);
}

const char *hub_input_bind_default(int bind, bool pad) { return pad ? k_default_pad[bind] : k_default_keys[bind]; }

void hub_input_bind_label(int bind, bool pad, char *text, int n) {
  /* Nomes curtos, como nos controles; as setas têm nome em todo teclado. */
  static const struct {
    const char *name, *label;
  } k_pad[] = {{"a", "A"}, {"b", "B"}, {"x", "X"}, {"y", "Y"}, {"back", "SELECT"}, {"start", "START"},
               {"leftshoulder", "L1"}, {"rightshoulder", "R1"}, {"lefttrigger", "L2"}, {"righttrigger", "R2"},
               {"leftstick", "L3"}, {"rightstick", "R3"}};
  static const struct {
    const char *name, *dir;
  } k_dpad[] = {{"dpup", "Cima"}, {"dpdown", "Baixo"}, {"dpleft", "Esquerda"}, {"dpright", "Direita"}};
  const char *v = hub_input_bind_value(bind, pad);
  if (pad)
    for (size_t i = 0; i < sizeof(k_pad) / sizeof(k_pad[0]); i++)
      if (strcmp(k_pad[i].name, v) == 0) v = k_pad[i].label;
  for (int i = 0; pad && i < 4; i++)
    if (strcmp(k_dpad[i].name, v) == 0) {
      snprintf(text, (size_t)n, "D-pad %s", tr(k_dpad[i].dir));
      return;
    }
  snprintf(text, (size_t)n, "%s", v);
}

void hub_input_capture(bool pad) { I.capture = pad ? CAPTURE_PAD : CAPTURE_KEY; }
void hub_input_capture_stop(void) { I.capture = CAPTURE_OFF; }
const char *hub_input_captured(void) { return I.captured; }

/* Esperando um botão para mapear: nada vai para os menus. */
static InputAction capture_event(const SDL_Event *e) {
  if (e->type == SDL_KEYDOWN) {
    SDL_Scancode sc = e->key.keysym.scancode;
    if (e->key.repeat) return INPUT_ACTION_NONE;
    if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_AC_BACK) {
      I.capture = CAPTURE_OFF;
      return INPUT_ACTION_CAPTURE_CANCEL;
    }
    /* As teclas do próprio hub não servem para o jogo. */
    if (I.capture != CAPTURE_KEY || (sc >= SDL_SCANCODE_F1 && sc <= SDL_SCANCODE_F12)) return INPUT_ACTION_NONE;
    const char *name = SDL_GetScancodeName(sc);
    if (!name || !name[0]) return INPUT_ACTION_NONE;
    snprintf(I.captured, sizeof(I.captured), "%s", name);
    I.capture = CAPTURE_OFF;
    return INPUT_ACTION_CAPTURED;
  }
  if (I.capture != CAPTURE_PAD) return INPUT_ACTION_NONE;
  int v = -1;
  if (e->type == SDL_CONTROLLERBUTTONDOWN && e->cbutton.button != SDL_CONTROLLER_BUTTON_GUIDE) v = e->cbutton.button;
  if (e->type == SDL_CONTROLLERAXISMOTION && e->caxis.value > TRIGGER_ON * 2 &&
      (e->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT || e->caxis.axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT))
    v = PAD_TRIGGER(e->caxis.axis);
  if (v < 0 || !pad_name(v)[0]) return INPUT_ACTION_NONE;
  snprintf(I.captured, sizeof(I.captured), "%s", pad_name(v));
  I.capture = CAPTURE_OFF;
  return INPUT_ACTION_CAPTURED;
}

void hub_input_shutdown(void) {
  for (int i = 0; i < MAX_PADS; i++)
    if (I.pads[i]) SDL_GameControllerClose(I.pads[i]);
  memset(I.pads, 0, sizeof(I.pads));
  if (I.haptic) SDL_HapticClose(I.haptic);
  I.haptic = NULL;
  I.haptic_state = 0;
}

static void open_pad(int device) {
  if (!SDL_IsGameController(device)) return;
  SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(device);
  for (int i = 0; i < MAX_PADS; i++)
    if (I.pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(I.pads[i])) == id) return;
  for (int i = 0; i < MAX_PADS; i++)
    if (!I.pads[i]) {
      I.pads[i] = SDL_GameControllerOpen(device);
      return;
    }
}

static void close_pad(SDL_JoystickID id) {
  for (int i = 0; i < MAX_PADS; i++)
    if (I.pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(I.pads[i])) == id) {
      SDL_GameControllerClose(I.pads[i]);
      I.pads[i] = NULL;
    }
}

InputAction hub_input_handle_event(const void *sdl_event) {
  const SDL_Event *e = (const SDL_Event *)sdl_event;
  switch (e->type) {
  case SDL_QUIT:
    return INPUT_ACTION_QUIT;
  case SDL_APP_WILLENTERBACKGROUND:
    return INPUT_ACTION_PAUSE;
  case SDL_CONTROLLERDEVICEADDED:
    open_pad(e->cdevice.which);
    return INPUT_ACTION_NONE;
  case SDL_CONTROLLERDEVICEREMOVED:
    close_pad(e->cdevice.which);
    return INPUT_ACTION_NONE;
  default:
    break;
  }
  if (I.capture != CAPTURE_OFF) return capture_event(e);
  switch (e->type) {
  case SDL_KEYDOWN: {
    SDL_Scancode sc = e->key.keysym.scancode;
    if (sc != SDL_SCANCODE_AC_BACK) I.pad_last = false;
    if (sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_F1 || sc == SDL_SCANCODE_AC_BACK) return e->key.repeat ? INPUT_ACTION_NONE : INPUT_ACTION_MENU;
    if (sc == SDL_SCANCODE_F11 || (sc == SDL_SCANCODE_RETURN && (e->key.keysym.mod & KMOD_ALT)))
      return e->key.repeat ? INPUT_ACTION_NONE : INPUT_ACTION_FULLSCREEN;
    if (sc == SDL_SCANCODE_F12) return e->key.repeat ? INPUT_ACTION_NONE : INPUT_ACTION_SCREENSHOT;
    if (sc == SDL_SCANCODE_F2) return e->key.repeat ? INPUT_ACTION_NONE : INPUT_ACTION_NEXT_FILTER;
    if (sc == SDL_SCANCODE_F3) return e->key.repeat ? INPUT_ACTION_NONE : INPUT_ACTION_NEXT_ASPECT;
    if (sc == SDL_SCANCODE_F5) return e->key.repeat ? INPUT_ACTION_NONE : INPUT_ACTION_SAVE_STATE;
    if (sc == SDL_SCANCODE_F8) return e->key.repeat ? INPUT_ACTION_NONE : INPUT_ACTION_LOAD_STATE;
    if (sc == SDL_SCANCODE_TAB) return e->key.repeat ? INPUT_ACTION_NONE : INPUT_ACTION_OPTIONS;
    if (sc == SDL_SCANCODE_UP) return INPUT_ACTION_UP;
    if (sc == SDL_SCANCODE_DOWN) return INPUT_ACTION_DOWN;
    if (sc == SDL_SCANCODE_LEFT) return INPUT_ACTION_LEFT;
    if (sc == SDL_SCANCODE_RIGHT) return INPUT_ACTION_RIGHT;
    if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER || sc == I.key[SNES_B] || sc == I.key[SNES_A])
      return INPUT_ACTION_ACCEPT;
    if (sc == SDL_SCANCODE_BACKSPACE || sc == I.key[SNES_Y]) return INPUT_ACTION_BACK;
    for (int b = 0; b < INPUT_BIND_COUNT; b++)
      if (sc == I.key[b]) return INPUT_ACTION_NONE; /* mapeada no jogo: não é atalho */
    if (e->key.repeat) return INPUT_ACTION_NONE;
    if (sc == SDL_SCANCODE_M) return INPUT_ACTION_PROFILE;
    if (sc == SDL_SCANCODE_T) return INPUT_ACTION_SUBTANK;
    if (sc == SDL_SCANCODE_0) return INPUT_ACTION_WEAPON_0;
    if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9)
      return (InputAction)(INPUT_ACTION_WEAPON_0 + 1 + (int)(sc - SDL_SCANCODE_1));
    return INPUT_ACTION_NONE;
  }
  case SDL_CONTROLLERBUTTONDOWN:
    I.pad_last = true;
    switch (e->cbutton.button) {
    case SDL_CONTROLLER_BUTTON_GUIDE: return INPUT_ACTION_MENU;
    case SDL_CONTROLLER_BUTTON_DPAD_UP: return INPUT_ACTION_UP;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return INPUT_ACTION_DOWN;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return INPUT_ACTION_LEFT;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return INPUT_ACTION_RIGHT;
    case SDL_CONTROLLER_BUTTON_A: return INPUT_ACTION_ACCEPT;
    case SDL_CONTROLLER_BUTTON_B: return INPUT_ACTION_BACK;
    case SDL_CONTROLLER_BUTTON_Y: return INPUT_ACTION_OPTIONS;
    case SDL_CONTROLLER_BUTTON_X: return INPUT_ACTION_PROFILE;
    default: return INPUT_ACTION_NONE;
    }
  case SDL_CONTROLLERAXISMOTION: {
    if (e->caxis.axis > SDL_CONTROLLER_AXIS_LEFTY) return INPUT_ACTION_NONE;
    int slot = -1;
    for (int i = 0; i < MAX_PADS; i++)
      if (I.pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(I.pads[i])) == e->caxis.which)
        slot = i;
    if (slot < 0) return INPUT_ACTION_NONE;
    int dir = e->caxis.value < -AXIS_DEADZONE * 2 ? -1 : e->caxis.value > AXIS_DEADZONE * 2 ? 1 : 0;
    int *last = &I.axis_dir[slot][e->caxis.axis];
    if (dir == *last) return INPUT_ACTION_NONE;
    *last = dir;
    if (!dir) return INPUT_ACTION_NONE;
    I.pad_last = true;
    if (e->caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) return dir < 0 ? INPUT_ACTION_LEFT : INPUT_ACTION_RIGHT;
    return dir < 0 ? INPUT_ACTION_UP : INPUT_ACTION_DOWN;
  }
  default:
    return INPUT_ACTION_NONE;
  }
}

uint16_t hub_input_snes_buttons(void) {
  const Uint8 *keys = SDL_GetKeyboardState(NULL);
  uint16_t held = 0;
  for (int b = 0; b < SNES_BUTTON_COUNT; b++) {
    bool on = keys[I.key[b]] != 0;
    for (int p = 0; p < MAX_PADS && !on; p++) {
      SDL_GameController *gc = I.pads[p];
      if (!gc) continue;
      if (pad_down(gc, I.pad[b])) on = true;
      int ax = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTX);
      int ay = SDL_GameControllerGetAxis(gc, SDL_CONTROLLER_AXIS_LEFTY);
      if ((b == SNES_LEFT && ax < -AXIS_DEADZONE) || (b == SNES_RIGHT && ax > AXIS_DEADZONE) ||
          (b == SNES_UP && ay < -AXIS_DEADZONE) || (b == SNES_DOWN && ay > AXIS_DEADZONE))
        on = true;
    }
    if (on) held |= (uint16_t)(1u << b);
  }
  held |= touch_snes_buttons();
  /* Direções opostas ao mesmo tempo não existem no controle original. */
  if ((held & (1u << SNES_LEFT)) && (held & (1u << SNES_RIGHT))) held &= (uint16_t)(0xFFFFu ^ (3u << SNES_LEFT));
  if ((held & (1u << SNES_UP)) && (held & (1u << SNES_DOWN))) held &= (uint16_t)(0xFFFFu ^ (3u << SNES_UP));
  return held;
}

bool hub_input_bind_down(int bind) {
  if (touch_bind_down(bind) || SDL_GetKeyboardState(NULL)[I.key[bind]]) return true;
  for (int p = 0; p < MAX_PADS; p++)
    if (I.pads[p] && pad_down(I.pads[p], I.pad[bind])) return true;
  return false;
}

bool hub_input_rewind(void) { return touch_rewind() || hub_input_bind_down(INPUT_BIND_REWIND); }

void hub_input_right_stick(float *x, float *y) {
  touch_wheel_stick(x, y);
  float best = *x * *x + *y * *y;
  for (int p = 0; p < MAX_PADS; p++) {
    if (!I.pads[p]) continue;
    float ax = (float)SDL_GameControllerGetAxis(I.pads[p], SDL_CONTROLLER_AXIS_RIGHTX) / 32767.0f;
    float ay = (float)SDL_GameControllerGetAxis(I.pads[p], SDL_CONTROLLER_AXIS_RIGHTY) / 32767.0f;
    if (ax * ax + ay * ay <= best) continue;
    best = ax * ax + ay * ay;
    *x = ax;
    *y = ay;
  }
}

bool hub_input_right_stick_click(void) {
  for (int b = 0; b < INPUT_BIND_COUNT; b++)
    if (I.pad[b] == SDL_CONTROLLER_BUTTON_RIGHTSTICK) return false;
  for (int p = 0; p < MAX_PADS; p++)
    if (I.pads[p] && SDL_GameControllerGetButton(I.pads[p], SDL_CONTROLLER_BUTTON_RIGHTSTICK)) return true;
  return false;
}

#ifdef __ANDROID__
/* O SDL 2 não vibra os controles do Android pelo SDL_GameControllerRumble; o
 * motor (o do controle embutido ou o do aparelho) aparece como háptico. */
static void android_rumble(float strength, int ms) {
  if (!I.haptic_state) {
    I.haptic_state = -1;
    if (SDL_InitSubSystem(SDL_INIT_HAPTIC) == 0) {
      for (int p = 0; p < MAX_PADS && !I.haptic; p++)
        if (I.pads[p]) I.haptic = SDL_HapticOpenFromJoystick(SDL_GameControllerGetJoystick(I.pads[p]));
      for (int i = SDL_NumHaptics() - 1; i >= 0 && !I.haptic; i--) I.haptic = SDL_HapticOpen(i);
      if (I.haptic && SDL_HapticRumbleInit(I.haptic) == 0) I.haptic_state = 1;
    }
    fprintf(stderr, "input: vibração %s\n", I.haptic_state > 0 ? "pelo háptico" : "indisponível");
  }
  if (I.haptic_state > 0) SDL_HapticRumblePlay(I.haptic, strength, (Uint32)ms);
}
#endif

void hub_input_rumble(float low, float high, int ms) {
  bool done = false;
  if (I.pad_last)
    for (int p = 0; p < MAX_PADS; p++)
      if (I.pads[p] &&
          SDL_GameControllerRumble(I.pads[p], (Uint16)(low * 65535.0f), (Uint16)(high * 65535.0f), (Uint32)ms) == 0)
        done = true;
#ifdef __ANDROID__
  if (!done) android_rumble(low > high ? low : high, ms);
#else
  (void)done;
#endif
}
