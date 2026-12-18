/* Pandory DX: SDL 2.0.7 compatibility. Everything is guarded, so a newer SDL changes nothing. */
#ifndef PANDORY_SDL207_H
#define PANDORY_SDL207_H
#include "SDL.h"
#if defined(PANDORY_DX) && !SDL_VERSION_ATLEAST(2,0,16)
/* The cabinet has no window manager that could steal keys: keyboard capture is a no-op. */
# ifndef SDL_HINT_ALLOW_ALT_TAB_WHILE_GRABBED
#  define SDL_HINT_ALLOW_ALT_TAB_WHILE_GRABBED "SDL_ALLOW_ALT_TAB_WHILE_GRABBED"
# endif
/* SDL 2.0.7 always lets the buffer size change; the flag arrived in 2.0.9 and is ignored here. */
# ifndef SDL_AUDIO_ALLOW_SAMPLES_CHANGE
#  define SDL_AUDIO_ALLOW_SAMPLES_CHANGE 0x00000008
# endif
static inline void SDL_SetWindowKeyboardGrab(SDL_Window *w, SDL_bool g) { (void)w; (void)g; }
static inline SDL_bool SDL_GetWindowKeyboardGrab(SDL_Window *w) { (void)w; return SDL_FALSE; }
#endif
#endif
