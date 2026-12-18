/* Pandory DX: GPU presentation for DOSBox-X through SDL's renderer, with an optional picture thread.
 *
 * The emulator draws into a CPU frame buffer (the sdl.surface the rest of DOSBox-X already knows). Present() sends it to a
 * streaming texture and the GPU scales it to the destination rectangle. With the picture thread, the upload, the draw and
 * SDL_RenderPresent (which waits for the display) run on a second core, and the emulation goes on with the next frame.
 * The GL context is handed over once at start (playbook 6.2) and handed back when the thread stops.
 *
 * Switches (environment): DOSBOXX_GPU=0 turns the whole thing off (the old window-surface output is used),
 * DOSBOXX_RENDER_THREAD=0 keeps the GPU but does everything on the emulation thread, DOSBOXX_FILTER=nearest|linear.
 */
#ifndef PANDORY_GPU_H
#define PANDORY_GPU_H

#include "SDL.h"

namespace pgpu {

bool Wanted();                                  /* DOSBOXX_GPU is not 0 */
/* Creates (or adopts) the window's renderer and a streaming ABGR8888 texture of w x h. false = fall back to the surface. */
bool Create(SDL_Window *window, int w, int h, const SDL_Rect &dst);
void Destroy();                                 /* stops the thread, frees the texture; the renderer stays with the window */
bool Active();
/* pixels: w x h ABGR8888 frame as the emulation left it. Returns when the frame is handed over (threaded) or shown. */
void Present(const void *pixels, int pitch);
const char *Describe();

} /* namespace pgpu */

#endif
