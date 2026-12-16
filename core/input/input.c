/* Entrada do hub: ver input.h. */
#include "input.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>

#include "touch.h"

const char *const snes_button_names[SNES_BUTTON_COUNT] = {"B",    "Y",     "SELECT", "START",
                                                          "UP",   "DOWN",  "LEFT",   "RIGHT",
                                                          "A",    "X",     "L",      "R"};

static const char *const k_default_keys[SNES_BUTTON_COUNT] = {
    "Z", "A", "Right Shift", "Return", "Up", "Down", "Left", "Right", "X", "S", "Q", "W"};

static const char *const k_default_pad[SNES_BUTTON_COUNT] = {
    "a", "x", "back", "start", "dpup", "dpdown", "dpleft", "dpright", "b", "y", "leftshoulder",
    "rightshoulder"};

#define AXIS_DEADZONE 12000
#define MAX_PADS 4

static struct {
  SDL_Scancode key[SNES_BUTTON_COUNT];
  SDL_GameControllerButton pad[SNES_BUTTON_COUNT];
  SDL_GameController *pads[MAX_PADS];
  int axis_dir[MAX_PADS][2]; /* direção do analógico já anunciada aos menus */
  bool pad_last;              /* o último aperto foi num controle (dicas) */
} I;

bool hub_input_pad_used(void) { return I.pad_last; }

void hub_input_init(const Options *o) {
  memset(&I, 0, sizeof(I));
  for (int b = 0; b < SNES_BUTTON_COUNT; b++) {
    char key[64];
    snprintf(key, sizeof(key), "input.kb.%s", snes_button_names[b]);
    const char *name = options_get(o, key, k_default_keys[b]);
    I.key[b] = SDL_GetScancodeFromName(name);
    if (I.key[b] == SDL_SCANCODE_UNKNOWN) {
      fprintf(stderr, "input: tecla desconhecida '%s' em %s; usando o padrão\n", name, key);
      I.key[b] = SDL_GetScancodeFromName(k_default_keys[b]);
    }
    snprintf(key, sizeof(key), "input.pad.%s", snes_button_names[b]);
    name = options_get(o, key, k_default_pad[b]);
    I.pad[b] = SDL_GameControllerGetButtonFromString(name);
    if (I.pad[b] == SDL_CONTROLLER_BUTTON_INVALID) {
      fprintf(stderr, "input: botão desconhecido '%s' em %s; usando o padrão\n", name, key);
      I.pad[b] = SDL_GameControllerGetButtonFromString(k_default_pad[b]);
    }
  }
}

void hub_input_shutdown(void) {
  for (int i = 0; i < MAX_PADS; i++)
    if (I.pads[i]) SDL_GameControllerClose(I.pads[i]);
  memset(I.pads, 0, sizeof(I.pads));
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
      if (SDL_GameControllerGetButton(gc, I.pad[b])) on = true;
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
