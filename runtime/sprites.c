/* Sprite interpolation (60 fps sprite motion).

   Chaos Control redraws its sprite overlay every field (60 Hz), but the
   positions come from per-picture tables and only change when a new MPEG
   picture is shown, at most 25 times a second.
   This hook sits on the game's blitter, AffSprAsm ($100494):

     d0 = sprite frame, d1 = x, 4(sp) = y (word at 6(sp)),
     8(sp) = target buffer, 12(sp) = compiled sprite table.

   The game calls it twice per field: from $105B6C with the "erase" sprite
   table for the positions it drew two fields earlier in that buffer (it
   double-buffers), then from $105BE4 with the draw table for the new list.
   Sprites are identified by their slot in the list.  The game's positions
   follow targets in the video and change every two to seven fields, by
   irregular steps; each field the drawn position moves most of the way
   (EASE) toward the game's position, so motion is spread over every 60 Hz
   field without overshooting.  Large jumps and new sprites snap.  The
   erase pass is redirected to wherever each sprite was actually drawn, so
   nothing is left behind.

   Only what is drawn changes: the game's own positions (used for shooting
   and collisions) are untouched.  Toggle with F6. */
#include "recomp.h"
#include "runtime.h"
#include <string.h>

int g_interp_sprites = 1;

#define RET_ERASE 0x105BA8u     /* return address of the erase pass */
#define RET_DRAW  0x105C1Au     /* return address of the draw pass */
#define MAXSLOT   64
#define MAXBUF    4
#define MAXSTEP   48            /* larger jumps are cuts, not motion */

typedef struct {
    int valid;
    float sx, sy;               /* where the sprite is drawn (eased toward the game's position) */
    unsigned seen_at;           /* field this slot was last drawn */
} Track;

#define EASE 0.6f               /* fraction of the remaining distance covered each field */

typedef struct {
    uint32_t addr;              /* target buffer */
    int n;
    struct { int16_t gx, gy, dx, dy; uint16_t frame; } e[MAXSLOT];   /* game pos -> drawn pos */
} Drawn;

static struct {
    Track t[MAXSLOT];
    Drawn d[MAXBUF];
    int next_buf;
    int slot;                   /* index within the current draw pass */
    unsigned pass_field;
    uint32_t pass_buf;
    int pass_n;
} sp;

static Drawn *drawn_for(uint32_t buf, int create) {
    for (int i = 0; i < MAXBUF; i++) if (sp.d[i].addr == buf) return &sp.d[i];
    if (!create) return NULL;
    Drawn *d = &sp.d[sp.next_buf];
    sp.next_buf = (sp.next_buf + 1) % MAXBUF;
    memset(d, 0, sizeof *d);
    d->addr = buf;
    return d;
}

static int iabs(int v) { return v < 0 ? -v : v; }

uint32_t hook_affsprasm(uint32_t pc) {
    extern int g_interp_all;
    if (pc != 0x100494u || g_interp_all) return orig_f_100494(pc);
    uint32_t ret = RL(A(7));
    uint32_t buf = RL(A(7) + 8);
    int16_t gx = (int16_t)D(1), gy = (int16_t)RW(A(7) + 6);
    uint16_t frame = (uint16_t)D(0);
    int16_t dx = gx, dy = gy;
    unsigned now = video_field_count();

    if (ret == RET_ERASE) {
        /* erase where this sprite was really drawn in this buffer */
        /* this buffer's record first, then any other */
        Drawn *first = drawn_for(buf, 0);
        int done = 0;
        for (int pass = 0; pass < 2 && !done; pass++) {
            for (int b = 0; b < MAXBUF && !done; b++) {
                Drawn *d = pass == 0 ? first : &sp.d[b];
                if (!d || (pass == 1 && d == first)) { if (pass == 0) break; continue; }
                for (int i = 0; i < d->n; i++) {
                    if (d->e[i].gx == gx && d->e[i].gy == gy && d->e[i].frame == frame) {
                        dx = d->e[i].dx; dy = d->e[i].dy;
                        d->e[i].frame = 0xFFFF;     /* used */
                        done = 1;
                        break;
                    }
                }
                if (pass == 0) break;
            }
        }
    } else if (ret == RET_DRAW) {
        if (sp.pass_field != now || sp.pass_buf != buf) {
            sp.pass_field = now;
            sp.pass_buf = buf;
            sp.slot = 0;
            Drawn *d = drawn_for(buf, 1);
            d->n = 0;
        }
        int k = sp.slot++;
        if (k < MAXSLOT) {
            Track *t = &sp.t[k];
            int jump = !t->valid || now - t->seen_at > 4 ||
                       iabs(gx - (int)t->sx) + iabs(gy - (int)t->sy) > MAXSTEP;
            if (jump || !g_interp_sprites) {
                t->valid = 1;
                t->sx = gx; t->sy = gy;
            } else {
                /* ease toward the game's position: smooth, never overshoots */
                t->sx += (gx - t->sx) * EASE;
                t->sy += (gy - t->sy) * EASE;
                if (t->sx - gx < 1.0f && gx - t->sx < 1.0f) t->sx = gx;
                if (t->sy - gy < 1.0f && gy - t->sy < 1.0f) t->sy = gy;
            }
            t->seen_at = now;
            dx = (int16_t)(t->sx < 0 ? t->sx - 0.5f : t->sx + 0.5f);
            dy = (int16_t)(t->sy < 0 ? t->sy - 0.5f : t->sy + 0.5f);
            Drawn *d = drawn_for(buf, 1);
            if (d->n < MAXSLOT) {
                d->e[d->n].gx = gx; d->e[d->n].gy = gy;
                d->e[d->n].dx = dx; d->e[d->n].dy = dy;
                d->e[d->n].frame = frame;
                d->n++;
            }
        }
    }
    {
        static unsigned stat_field, n_draw, n_erase, n_other, n_adj;
        if (ret == RET_DRAW) n_draw++; else if (ret == RET_ERASE) n_erase++; else n_other++;
        if (dx != gx || dy != gy) n_adj++;
        if (log_level >= 3) TRACE("spr f%u %s slot %d frame %u game %d,%d drawn %d,%d", now,
                                  ret == RET_DRAW ? "draw" : ret == RET_ERASE ? "erase" : "other",
                                  ret == RET_DRAW ? sp.slot - 1 : -1, frame, gx, gy, dx, dy);
        if (now - stat_field >= 300) {
            TRACE("sprites: %u draws, %u erases, %u other, %u adjusted in %u fields", n_draw, n_erase, n_other, n_adj, now - stat_field);
            stat_field = now; n_draw = n_erase = n_other = n_adj = 0;
        }
    }
    if (dx == gx && dy == gy) return orig_f_100494(pc);
    /* draw at the adjusted position: change the arguments, call, restore */
    uint32_t sd1 = D(1);
    uint16_t sy = RW(A(7) + 6);
    D(1) = (D(1) & 0xFFFF0000u) | (uint16_t)dx;
    WW(A(7) + 6, (uint16_t)dy);
    uint32_t r = orig_f_100494(pc);
    D(1) = sd1;
    WW(A(7) + 2, sy);           /* rts popped the return address: y is now at 2(sp) */
    return r;
}

void sprites_state(SState *s) {
    SS(s, sp);
}
