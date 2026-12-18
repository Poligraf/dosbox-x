/* Pandory DX: GPU presentation for DOSBox-X (see pandory_gpu.h). */
#include "pandory_gpu.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

namespace pgpu {

static SDL_Window   *g_win = NULL;
static SDL_Renderer *g_ren = NULL;
static SDL_Texture  *g_tex = NULL;
static SDL_GLContext g_ctx = NULL;
static int g_w = 0, g_h = 0;
static SDL_Rect g_dst = {0, 0, 0, 0};
static bool g_threaded = false;
static char g_desc[160] = "off";

/* picture thread state */
static SDL_Thread *g_thr = NULL;
static SDL_mutex  *g_mx = NULL;
static SDL_cond   *g_cv = NULL;
static bool g_job = false, g_busy = false, g_quit = false;
static Uint8 *g_hand = NULL;            /* the copy the thread reads while the emulation draws the next frame */
static int g_handPitch = 0;
static Uint32 g_frames = 0, g_dropWaits = 0;

static bool EnvOn(const char *name) {
    const char *e = getenv(name);
    return !(e != NULL && e[0] == '0');
}

bool Wanted() { return EnvOn("DOSBOXX_GPU"); }
bool Active() { return g_tex != NULL; }
const char *Describe() { return g_desc; }

static void Draw(const void *pixels, int pitch) {
    SDL_UpdateTexture(g_tex, NULL, pixels, pitch);
    SDL_RenderClear(g_ren);
    SDL_RenderCopy(g_ren, g_tex, NULL, &g_dst);
    SDL_RenderPresent(g_ren);
}

static int PictureThread(void *) {
    /* the one hand-over: this thread takes the GL context and keeps it until it stops */
    if (g_ctx) SDL_GL_MakeCurrent(g_win, g_ctx);
    SDL_LockMutex(g_mx);
    for (;;) {
        while (!g_job && !g_quit) SDL_CondWait(g_cv, g_mx);
        if (!g_job && g_quit) break;
        g_job = false;
        SDL_UnlockMutex(g_mx);
        Draw(g_hand, g_handPitch);
        SDL_LockMutex(g_mx);
        g_busy = false;
        SDL_CondBroadcast(g_cv);
    }
    SDL_UnlockMutex(g_mx);
    if (g_ctx) SDL_GL_MakeCurrent(g_win, NULL);    /* hand the context back (the main thread takes it again in Destroy) */
    return 0;
}

static void StopThread() {
    if (!g_thr) return;
    SDL_LockMutex(g_mx);
    g_quit = true;
    SDL_CondBroadcast(g_cv);
    SDL_UnlockMutex(g_mx);
    SDL_WaitThread(g_thr, NULL);
    g_thr = NULL;
    SDL_DestroyCond(g_cv); g_cv = NULL;
    SDL_DestroyMutex(g_mx); g_mx = NULL;
    free(g_hand); g_hand = NULL;
    if (g_ctx) SDL_GL_MakeCurrent(g_win, g_ctx);    /* the main thread owns the context again */
    fprintf(stderr, "gpu: picture thread stopped after %u frames (%u waited for the previous one)\n", (unsigned)g_frames, (unsigned)g_dropWaits);
}

/* DOSBOXX_GPU_DUMP=<prefix> (tests only): when a mode ends, the last picture is saved as <prefix><n>.bmp, read back from the renderer. */
static void DumpLast() {
    const char *p = getenv("DOSBOXX_GPU_DUMP");
    static int n = 0;
    if (!p || !g_ren || !g_win || g_frames == 0) return;
    int ww = 0, wh = 0; SDL_GetRendererOutputSize(g_ren, &ww, &wh);
    SDL_Surface *sf = SDL_CreateRGBSurfaceWithFormat(0, ww, wh, 32, SDL_PIXELFORMAT_ARGB8888);
    if (!sf) return;
    if (SDL_RenderReadPixels(g_ren, NULL, SDL_PIXELFORMAT_ARGB8888, sf->pixels, sf->pitch) == 0) {
        char name[512]; snprintf(name, sizeof(name), "%s%d.bmp", p, n++);
        SDL_SaveBMP(sf, name);
        fprintf(stderr, "gpu: dumped %s (%dx%d)\n", name, ww, wh);
    }
    SDL_FreeSurface(sf);
}

void Destroy() {
    StopThread();
    DumpLast();
    if (g_tex) { SDL_DestroyTexture(g_tex); g_tex = NULL; }
    g_threaded = false;
    g_ren = NULL;
    g_ctx = NULL;
    g_win = NULL;
    snprintf(g_desc, sizeof(g_desc), "off");
}

bool Create(SDL_Window *window, int w, int h, const SDL_Rect &dst) {
    Destroy();
    if (!window || w <= 0 || h <= 0) return false;
    g_win = window; g_w = w; g_h = h; g_dst = dst;
    g_frames = g_dropWaits = 0;

    /* a renderer that SDL already made for this window (the window-surface code of the menus makes one) is reused */
    g_ren = SDL_GetRenderer(window);
    bool created = false;
    if (!g_ren) {
        g_ren = SDL_CreateRenderer(window, -1, getenv("DOSBOXX_GPU_SOFTWARE") ? 0 : SDL_RENDERER_ACCELERATED);
        created = true;
    }
    if (!g_ren) { fprintf(stderr, "gpu: no renderer: %s\n", SDL_GetError()); g_win = NULL; return false; }

    SDL_RendererInfo info; memset(&info, 0, sizeof(info));
    SDL_GetRendererInfo(g_ren, &info);
    bool accel = (info.flags & SDL_RENDERER_ACCELERATED) != 0;
    /* DOSBOXX_GPU_SOFTWARE=1 is for tests on a PC without a GPU (qemu): it accepts SDL's software renderer. */
    if (!accel && getenv("DOSBOXX_GPU_SOFTWARE") == NULL) {
        fprintf(stderr, "gpu: renderer %s is not accelerated, using the surface output instead\n", info.name ? info.name : "?");
        if (created) SDL_DestroyRenderer(g_ren);
        g_ren = NULL; g_win = NULL;
        return false;
    }

    /* the texture filter is fixed when the texture is made (SDL 2.0.7): set the hint around the creation */
    const char *f = getenv("DOSBOXX_FILTER");
    bool nearest = (f != NULL && f[0] == 'n');
    const char *oldHint = SDL_GetHint(SDL_HINT_RENDER_SCALE_QUALITY);
    char saved[16]; snprintf(saved, sizeof(saved), "%s", oldHint ? oldHint : "");
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, nearest ? "0" : "1");
    g_tex = SDL_CreateTexture(g_ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, saved[0] ? saved : "0");
    if (!g_tex) {
        fprintf(stderr, "gpu: texture %dx%d failed: %s\n", w, h, SDL_GetError());
        if (created) SDL_DestroyRenderer(g_ren);
        g_ren = NULL; g_win = NULL;
        return false;
    }
    SDL_SetTextureBlendMode(g_tex, SDL_BLENDMODE_NONE);

    /* clear both buffers once so no stale picture shows around the image */
    SDL_RenderClear(g_ren); SDL_RenderPresent(g_ren);

    g_ctx = SDL_GL_GetCurrentContext();
    /* DOSBOXX_GPU_THREAD_FORCE=1 (tests only): run the picture thread without a GL context, to test the hand-over logic on a PC */
    bool wantThread = EnvOn("DOSBOXX_RENDER_THREAD") && (g_ctx != NULL || getenv("DOSBOXX_GPU_THREAD_FORCE") != NULL);
    if (wantThread) {
        g_handPitch = w * 4;
        g_hand = (Uint8 *)malloc((size_t)g_handPitch * (size_t)h);
        g_mx = SDL_CreateMutex(); g_cv = SDL_CreateCond();
        if (g_hand && g_mx && g_cv) {
            g_job = g_busy = g_quit = false;
            memset(g_hand, 0, (size_t)g_handPitch * (size_t)h);
            if (g_ctx) SDL_GL_MakeCurrent(window, NULL);       /* release once; the picture thread takes the context */
            g_thr = SDL_CreateThread(PictureThread, "pdx-picture", NULL);
            if (!g_thr) {
                if (g_ctx) SDL_GL_MakeCurrent(window, g_ctx);
                fprintf(stderr, "gpu: picture thread failed (%s), one thread\n", SDL_GetError());
            }
        }
        if (!g_thr) {
            if (g_cv) SDL_DestroyCond(g_cv); if (g_mx) SDL_DestroyMutex(g_mx);
            g_cv = NULL; g_mx = NULL; free(g_hand); g_hand = NULL;
        }
    }
    g_threaded = (g_thr != NULL);
    snprintf(g_desc, sizeof(g_desc), "renderer %s, texture %dx%d ABGR8888 %s, %s, to %d,%d %dx%d", info.name ? info.name : "?", w, h,
             nearest ? "nearest" : "linear", g_threaded ? "picture thread" : "one thread", dst.x, dst.y, dst.w, dst.h);
    fprintf(stderr, "gpu: %s\n", g_desc);
    return true;
}

void Present(const void *pixels, int pitch) {
    if (!g_tex) return;
    if (!g_threaded) { Draw(pixels, pitch); g_frames++; return; }
    SDL_LockMutex(g_mx);
    if (g_busy) { g_dropWaits++; while (g_busy) SDL_CondWait(g_cv, g_mx); }   /* every frame is drawn: wait for the previous one */
    SDL_UnlockMutex(g_mx);
    const Uint8 *src = (const Uint8 *)pixels;
    if (pitch == g_handPitch) memcpy(g_hand, src, (size_t)g_handPitch * (size_t)g_h);
    else for (int y = 0; y < g_h; y++) memcpy(g_hand + (size_t)y * g_handPitch, src + (size_t)y * pitch, (size_t)g_handPitch);
    SDL_LockMutex(g_mx);
    g_busy = true; g_job = true; g_frames++;
    SDL_CondBroadcast(g_cv);
    SDL_UnlockMutex(g_mx);
}

} /* namespace pgpu */
