/*
 * Pandory DX cabinet input layer for DOSBox-X.
 *
 * The cabinet has no mouse and, usually, no keyboard. Its buttons arrive as ordinary keys
 * (arrows, A-F, K-P, 1, 2, I, 9, PageUp/PageDown/Home/End). This layer turns them into
 * DOS-side input:
 *
 *   Player 1  arrows            DOS cursor keys AND joystick 1 directions
 *             A B C D           joystick 1 buttons (C, D repeat A, B on a 2-button stick)
 *             E / F             Esc / Enter
 *   Player 2  PgUp PgDn Home End  joystick 2 directions
 *             K L               joystick 2 buttons
 *             M N O P           Space / Ctrl / Esc / Enter
 *   Start 1 / Start 2           tap = Enter / Space; hold (or press a button meanwhile) = layer:
 *                               A=Y B=N C=Space D=Ctrl E=Alt F=Shift   (K=Y L=N M=Alt N=Shift for P2)
 *   Start 1 + Start 2           tap = open the DOSBox-X configuration tool, hold 1.5 s = quit
 *   Select (I or 9)             open the DOSBox-X configuration tool
 *   Scroll Lock or Insert       typing mode: every key goes to DOS untouched (USB keyboard)
 *
 * Pure logic: no SDL types, so it can be unit tested on the host.
 */
#ifndef PANDORY_CABINET_H
#define PANDORY_CABINET_H

#include <stdint.h>

namespace pandory {

/* SDL scancode values used here (SDL_scancode.h) */
enum {
    K_A = 4, K_B = 5, K_C = 6, K_D = 7, K_E = 8, K_F = 9, K_I = 12, K_K = 14, K_L = 15, K_M = 16,
    K_N = 17, K_O = 18, K_P = 19, K_Y = 28, K_1 = 30, K_2 = 31, K_9 = 38, K_ENTER = 40, K_ESC = 41,
    K_TAB = 43, K_SPACE = 44, K_SCROLLLOCK = 71, K_INSERT = 73, K_HOME = 74, K_PAGEUP = 75,
    K_END = 77, K_PAGEDOWN = 78, K_RIGHT = 79, K_LEFT = 80, K_DOWN = 81, K_UP = 82,
    K_LCTRL = 224, K_LSHIFT = 225, K_LALT = 226
};

/* Synthetic scancodes (no real key produces them). The mapper binds the joystick events to them. */
enum {
    SC_J0L = 480, SC_J0R, SC_J0U, SC_J0D, SC_J0B0, SC_J0B1, SC_J0B2, SC_J0B3,
    SC_J1L, SC_J1R, SC_J1U, SC_J1D, SC_J1B0, SC_J1B1,
    SC_FIRST = SC_J0L, SC_LAST = SC_J1B1
};

struct Out { int sc; bool down; };
enum Action { ACT_NONE = 0, ACT_GUI, ACT_QUIT };

class Cabinet {
public:
    enum { HOLD_MS = 250, QUIT_MS = 1500, TAP_MS = 60, MAXOUT = 8 };

    Cabinet() { Reset(); }

    bool Typing() const { return typing_; }

    /* Feed one host key event. Returns -1 when the event is not ours (let the normal path handle it),
     * otherwise the number of events written to out[] (possibly 0: the event was consumed). */
    int Key(int sc, bool down, uint32_t now, Out *out, Action &act) {
        act = ACT_NONE;
        if (sc < 0 || sc >= 512) return -1;
        int n = 0;

        if (down && (sc == K_SCROLLLOCK || sc == K_INSERT)) {
            if (!isdown_[sc]) {
                isdown_[sc] = true;
                typing_ = !typing_;
                n = ReleaseAll(out, n);
            }
            return n;
        }
        if (!down && (sc == K_SCROLLLOCK || sc == K_INSERT)) { isdown_[sc] = false; return 0; }
        if (typing_) return -1;
        if (!IsCabinetKey(sc)) return -1;

        if (down) { if (isdown_[sc]) return 0; isdown_[sc] = true; }
        else      { if (!isdown_[sc]) return 0; isdown_[sc] = false; }

        if (sc == K_1 || sc == K_2) return StartKey(sc == K_1 ? 0 : 1, down, now, out, act);

        if (sc == K_I || sc == K_9) { if (down) act = ACT_GUI; return 0; }

        if (!down) {                       /* release exactly what was sent on press */
            for (int i = 0; i < 2; i++) if (held_[sc][i]) { n = Push(out, n, held_[sc][i], false); held_[sc][i] = 0; }
            return n;
        }

        int p = (sc == K_K || sc == K_L || sc == K_M || sc == K_N || sc == K_O || sc == K_P ||
                 sc == K_PAGEUP || sc == K_PAGEDOWN || sc == K_HOME || sc == K_END) ? 1 : 0;
        /* a button pressed while Start is held and no chord: the layer is on at once */
        if (start_[p] && !chord_ && !layer_[p]) { layer_[p] = true; tap_[p] = false; }

        int o1 = 0, o2 = 0;
        Map(sc, layer_[p], o1, o2);
        held_[sc][0] = o1; held_[sc][1] = o2;
        if (o1) n = Push(out, n, o1, true);
        if (o2) n = Push(out, n, o2, true);
        return n;
    }

    /* Call regularly (every event-loop pass). */
    int Tick(uint32_t now, Out *out, Action &act) {
        act = ACT_NONE;
        int n = 0;
        for (int p = 0; p < 2; p++) {
            if (start_[p] && !chord_ && !layer_[p] && (uint32_t)(now - t_[p]) >= HOLD_MS) { layer_[p] = true; tap_[p] = false; }
            if (pend_[p] && (int32_t)(now - pendAt_[p]) >= 0) { n = Push(out, n, pend_[p], false); pend_[p] = 0; }
        }
        if (chord_ && !quit_ && (uint32_t)(now - chordAt_) >= QUIT_MS) { quit_ = true; act = ACT_QUIT; }
        return n;
    }

    /* Menu translation (used inside the DOSBox-X configuration tool, which has no mouse here):
     * returns the scancode to use, and sets shift for Shift+Tab. 0 = not a cabinet key. */
    static int UiKey(int sc, bool &shift) {
        shift = false;
        switch (sc) {
        case K_A: case K_K: case K_1: case K_2: return K_ENTER;
        case K_B: case K_L: case K_I: case K_9: case K_E: return K_ESC;
        case K_C: case K_M: return K_TAB;
        case K_D: case K_N: shift = true; return K_TAB;
        case K_PAGEUP: return K_UP;
        case K_PAGEDOWN: return K_DOWN;
        case K_HOME: return K_LEFT;
        case K_END: return K_RIGHT;
        case K_F: case K_P: return K_ENTER;
        default: return 0;
        }
    }

private:
    bool typing_, quit_, chord_;
    bool isdown_[512];
    int held_[512][2];
    bool start_[2], layer_[2], tap_[2];
    uint32_t t_[2], chordAt_;
    int pend_[2];
    uint32_t pendAt_[2];

    void Reset() {
        typing_ = quit_ = chord_ = false;
        for (int i = 0; i < 512; i++) { isdown_[i] = false; held_[i][0] = held_[i][1] = 0; }
        for (int p = 0; p < 2; p++) { start_[p] = layer_[p] = tap_[p] = false; t_[p] = 0; pend_[p] = 0; pendAt_[p] = 0; }
        chordAt_ = 0;
    }

    static int Push(Out *o, int n, int sc, bool down) {
        if (n < MAXOUT) { o[n].sc = sc; o[n].down = down; n++; }
        return n;
    }

    int ReleaseAll(Out *out, int n) {
        for (int sc = 0; sc < 512; sc++) {
            for (int i = 0; i < 2; i++) if (held_[sc][i]) { n = Push(out, n, held_[sc][i], false); held_[sc][i] = 0; }
            if (sc != K_SCROLLLOCK && sc != K_INSERT) isdown_[sc] = false;
        }
        for (int p = 0; p < 2; p++) { start_[p] = layer_[p] = tap_[p] = false; if (pend_[p]) { n = Push(out, n, pend_[p], false); pend_[p] = 0; } }
        chord_ = quit_ = false;
        return n;
    }

    static bool IsCabinetKey(int sc) {
        switch (sc) {
        case K_A: case K_B: case K_C: case K_D: case K_E: case K_F:
        case K_K: case K_L: case K_M: case K_N: case K_O: case K_P:
        case K_I: case K_9: case K_1: case K_2:
        case K_UP: case K_DOWN: case K_LEFT: case K_RIGHT:
        case K_PAGEUP: case K_PAGEDOWN: case K_HOME: case K_END: return true;
        default: return false;
        }
    }

    static void Map(int sc, bool layer, int &o1, int &o2) {
        o1 = o2 = 0;
        switch (sc) {
        case K_LEFT:  o1 = K_LEFT;  o2 = SC_J0L; break;
        case K_RIGHT: o1 = K_RIGHT; o2 = SC_J0R; break;
        case K_UP:    o1 = K_UP;    o2 = SC_J0U; break;
        case K_DOWN:  o1 = K_DOWN;  o2 = SC_J0D; break;
        case K_A: o1 = layer ? (int)K_Y : SC_J0B0; break;
        case K_B: o1 = layer ? (int)K_N : SC_J0B1; break;
        case K_C: o1 = layer ? (int)K_SPACE : SC_J0B2; break;
        case K_D: o1 = layer ? (int)K_LCTRL : SC_J0B3; break;
        case K_E: o1 = layer ? (int)K_LALT : K_ESC; break;
        case K_F: o1 = layer ? (int)K_LSHIFT : K_ENTER; break;
        case K_HOME:     o1 = SC_J1L; break;
        case K_END:      o1 = SC_J1R; break;
        case K_PAGEUP:   o1 = SC_J1U; break;
        case K_PAGEDOWN: o1 = SC_J1D; break;
        case K_K: o1 = layer ? (int)K_Y : SC_J1B0; break;
        case K_L: o1 = layer ? (int)K_N : SC_J1B1; break;
        case K_M: o1 = layer ? (int)K_LALT : K_SPACE; break;
        case K_N: o1 = layer ? (int)K_LSHIFT : K_LCTRL; break;
        case K_O: o1 = K_ESC; break;
        case K_P: o1 = K_ENTER; break;
        default: break;
        }
    }

    int StartKey(int p, bool down, uint32_t now, Out *out, Action &act) {
        int n = 0;
        int q = 1 - p;
        if (down) {
            start_[p] = true; t_[p] = now; layer_[p] = false; tap_[p] = true;
            if (start_[q]) {                       /* both Starts: chord */
                chord_ = true; chordAt_ = now; quit_ = false;
                tap_[0] = tap_[1] = false; layer_[0] = layer_[1] = false;
            }
            return 0;
        }
        bool wasTap = tap_[p] && !chord_ && (uint32_t)(now - t_[p]) < HOLD_MS;
        start_[p] = false; layer_[p] = false; tap_[p] = false;
        if (chord_) {
            if (!start_[q]) {                      /* both up */
                if (!quit_) act = ACT_GUI;
                chord_ = false; quit_ = false;
            }
            return 0;
        }
        if (wasTap) {
            int sc = (p == 0) ? K_ENTER : K_SPACE;
            if (pend_[p]) n = Push(out, n, pend_[p], false);
            n = Push(out, n, sc, true);
            pend_[p] = sc; pendAt_[p] = now + TAP_MS;
        }
        return n;
    }
};

} /* namespace pandory */

#endif
