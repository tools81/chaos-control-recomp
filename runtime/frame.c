/* Frame loop: one display field per iteration.

     poll input and hotkeys -> emulate one field -> (run-ahead) -> present

   Run-ahead: after the real field, the machine is snapshotted, N more
   fields are emulated with the same input, the last of them is shown, and
   the snapshot is restored.  What is displayed is then N fields ahead of
   the game's own input processing, which removes N fields of input lag.
   Run-ahead fields make no sound, write no files and log nothing.

   Hotkeys: F2 save state, F3 next slot, F4 load state, F5 invincibility,
   F6 sprite interpolation, F7 run-ahead 0/1/2. */
#include "recomp.h"
#include "runtime.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

int g_ahead;
int g_runahead = -1;        /* -1: default (1 with a window, 0 headless) */
int g_invincible;
int g_render_skip;
static volatile int field_ready;
int g_save_at = -1, g_save_at_slot, g_load_slot = -1;   /* test options */
static long fields_run;
static int slot;

void frame_field_done(void) { field_ready = 1; }
int frame_field_pending(void) { return field_ready; }

static void run_field(void) {
    field_ready = 0;
    cpu_run_until(&field_ready);
}

/* ---------------------------------------------------------------- cheats */
/* Chaos Control keeps its options in a block loaded from NVRAM (NvrFile,
   a6-27508).  Bit 1 of its first byte is the game's own invincibility
   option: the shield can no longer drop below 1, so the player cannot die.
   Enemies are unaffected.  While it is on, the shield (a6-24976) is also
   kept full so hits do not show. */
#define NVRFILE_OFF  (-27508)
#define SHIELD_OFF   (-24976)
#define SHIELD_FULL  0x1E0
static int invincible_applied;

static void apply_cheats(void) {
    uint32_t a6 = os9_main_a6();
    if (!a6) return;
    uint32_t opt = a6 + (uint32_t)NVRFILE_OFF, shield = a6 + (uint32_t)SHIELD_OFF;
    if (g_invincible) {
        WB(opt, RB(opt) | 0x02);
        WW(shield, SHIELD_FULL);
        invincible_applied = 1;
    } else if (invincible_applied) {
        WB(opt, RB(opt) & ~0x02);
        invincible_applied = 0;
    }
}

/* ---------------------------------------------------------------- hotkeys */
static void hotkeys(void) {
    int k;
    while ((k = host_take_hotkey()) != 0) {
        switch (k) {
        case 0x71: /* F2: save */
            if (state_save_file(slot) == 0) host_osd("State saved to slot %d", slot);
            else host_osd("Could not save slot %d", slot);
            break;
        case 0x72: /* F3: next slot */
            slot = (slot + 1) % 10;
            host_osd("Slot %d%s", slot, state_slot_exists(slot) ? "" : " (empty)");
            break;
        case 0x73: /* F4: load */
            if (!state_slot_exists(slot)) host_osd("Slot %d is empty", slot);
            else if (state_load_file(slot) == 0) host_osd("State loaded from slot %d", slot);
            else host_osd("Slot %d is from another version", slot);
            break;
        case 0x74: /* F5: invincibility */
            g_invincible = !g_invincible;
            host_osd("Invincibility %s", g_invincible ? "ON" : "OFF");
            break;
        case 0x75: /* F6: sprite interpolation */
            g_interp_sprites = !g_interp_sprites;
            host_osd("Sprite interpolation %s", g_interp_sprites ? "ON" : "OFF");
            break;
        case 0x76: /* F7: run-ahead */
            g_runahead = (g_runahead + 1) % 3;
            host_osd("Run-ahead: %d field%s", g_runahead, g_runahead == 1 ? "" : "s");
            break;
        }
    }
}

/* ---------------------------------------------------------------- loop */
static SState ra;   /* run-ahead snapshot, reused every field */

static void present(void) {
    host_osd_draw(video_fb, video_w, video_h);
    host_present(video_fb, video_w, video_h);
}

void frame_loop(void) {
    extern int g_headless;
    if (g_runahead < 0) g_runahead = g_headless ? 0 : 1;
    if (g_load_slot >= 0) {
        run_field();    /* let the machine reach a field boundary first */
        if (state_load_file(g_load_slot)) fatal("could not load state slot %d", g_load_slot);
        LOG("loaded state slot %d", g_load_slot);
    }
    for (;;) {
        if (fields_run == g_save_at) {
            if (state_save_file(g_save_at_slot)) fatal("could not save state slot %d", g_save_at_slot);
            LOG("saved state slot %d at field %ld", g_save_at_slot, fields_run);
        }
        fields_run++;
        host_poll();
        hotkeys();
        apply_cheats();
        g_render_skip = g_runahead > 0;     /* with run-ahead this field is never shown */
        run_field();
        g_render_skip = 0;
        if (g_runahead > 0) {
            if (state_save_mem(&ra) == 0) {
                g_ahead = 1;
                for (int i = 0; i < g_runahead; i++) {
                    apply_cheats();
                    g_render_skip = i < g_runahead - 1;
                    run_field();
                }
                g_render_skip = 0;
                g_ahead = 0;
                present();
                if (state_load_mem(&ra) != 0) fatal("run-ahead: could not restore the machine state");
                continue;
            }
            LOG("run-ahead: snapshot failed, disabled");
            g_runahead = 0;
        }
        present();
    }
}

/* a field finished inside a nested run (a child process run by F$Wait):
   present it without run-ahead or save states */
void frame_present_nested(void) {
    field_ready = 0;
    present();
    host_poll();
}
