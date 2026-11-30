// Copyright (C) 2026 Isamu Sam (isamutheguitar)
// SPDX-License-Identifier: GPL-3.0-or-later
//
// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with this program. If not, see <https://www.gnu.org/licenses/>.
// app.cpp: Dedicated Box App for Whammy pitch bend pedal (org.itg.whammy-box).
#include <resona/effects.hpp>
#include <resona/libc.h>
#include <resona/math.h>
#include <resona/platform.h>
#include <resona/rgb.h>
#include <resona/startup_helpers.h>
#include "itg_splash.h"

namespace {

static constexpr uint32_t kStoreMagic = 0x57484D31u;  // 'WHM1'
static constexpr uint16_t kStoreVersion = 1u;
static constexpr uint32_t kTimerPedalId = 1u;
static constexpr uint32_t kTimerPedalMs = 16u;
static constexpr const char *kPackId = "org.itg.whammy-dsp";
static constexpr const char *kPackVersion = "0.5.0";

enum DspParamIndex : uint32_t {
    P_PEDAL = 0,
    P_MODE = 1,
    P_MIX = 2,
};

enum PitchMode : uint8_t {
    MODE_UP_1OCT = 0,
    MODE_UP_2OCT = 1,
    MODE_DN_1OCT = 2,
    MODE_DN_2OCT = 3,
    MODE_COUNT = 4,
};

enum RiseTime : uint8_t {
    RISE_FAST = 0,   // 200 ms
    RISE_MID = 1,    // 400 ms
    RISE_SLOW = 2,   // 1000 ms
    RISE_VSLOW = 3,  // 1600 ms
    RISE_COUNT = 4,
};

enum FallTime : uint8_t {
    FALL_INSTANT = 0,  // 10 ms
    FALL_FAST = 1,     // 200 ms
    FALL_MID = 2,      // 400 ms
    FALL_SLOW = 3,     // 1000 ms
    FALL_VSLOW = 4,    // 1600 ms
    FALL_COUNT = 5,
};

enum SwMode : uint8_t {
    SW_TOGGLE = 0,
    SW_MOMENTARY = 1,
    SW_AUTO = 2,
    SW_MODE_COUNT = 3,
};

enum AutoPhase : uint8_t {
    AUTO_IDLE = 0,
    AUTO_RISING = 1,
    AUTO_PEAK_HOLD = 2,
};

enum FocusItem : uint8_t {
    FOCUS_MODE = 0,
    FOCUS_RISE = 1,
    FOCUS_FALL = 2,
    FOCUS_MIX = 3,
    FOCUS_SW_MODE = 4,
    FOCUS_MIDI_CC = 5,
    FOCUS_COUNT = 6,
};

enum ScreenMode : uint8_t {
    SCR_MAIN = 0,
    SCR_MENU = 1,
};

enum MenuRow : uint8_t {
    MENU_SAVE = 0,
    MENU_RESET = 1,
    MENU_BACK = 2,
    MENU_COUNT = 3,
};

struct WhammyStore {
    uint32_t magic;
    uint16_t version;
    uint8_t mode;      // 0..3
    uint8_t mix;       // 0..100
    uint8_t rise;      // 0..3
    uint8_t fall;      // 0..4
    uint8_t midi_cc;   // 0..127 (default 68)
    uint8_t sw_mode;   // 0: Toggle, 1: Momentary, 2: Auto
    uint8_t reserved[20];
};

static const char *const kSwModeNames[SW_MODE_COUNT] = {
    "TOGGLE", "MOMENT", "AUTO"
};

static const char *const kModeNames[MODE_COUNT] = {
    "UP +1 OCT", "UP +2 OCT", "DN -1 OCT", "DN -2 OCT"
};

static const char *const kModeShortNames[MODE_COUNT] = {
    "UP +1", "UP +2", "DN -1", "DN -2"
};

static const float kModeMaxSemi[MODE_COUNT] = {
    12.0f, 24.0f, -12.0f, -24.0f
};

static const char *const kRiseNames[RISE_COUNT] = {
    "FAST 200", "MID 400", "SLOW 1.0", "VSLW 1.6"
};

static const uint32_t kRiseMs[RISE_COUNT] = {
    200u, 400u, 1000u, 1600u
};

static const char *const kFallNames[FALL_COUNT] = {
    "INSTANT", "FAST 200", "MID 400", "SLOW 1.0", "VSLW 1.6"
};

static const uint32_t kFallMs[FALL_COUNT] = {
    10u, 200u, 400u, 1000u, 1600u
};

// 8 ENC2 quick presets: {rise, fall}
static const uint8_t kRfPresets[8][2] = {
    {RISE_FAST,  FALL_INSTANT},
    {RISE_FAST,  FALL_FAST},
    {RISE_MID,   FALL_INSTANT},
    {RISE_MID,   FALL_MID},
    {RISE_SLOW,  FALL_INSTANT},
    {RISE_SLOW,  FALL_SLOW},
    {RISE_VSLOW, FALL_INSTANT},
    {RISE_VSLOW, FALL_VSLOW},
};

static const char *const kRfPresetLabels[8] = {
    "FAST / INST", "FAST / FAST", "MID / INST", "MID / MID",
    "SLOW / INST", "SLOW / SLOW", "VSLW / INST", "VSLW / VSLW"
};

// Colors (RGB565)
static constexpr uint16_t COL_BG     = RESONA_RGB(12, 14, 20);
static constexpr uint16_t COL_PANEL  = RESONA_RGB(22, 26, 36);
static constexpr uint16_t COL_HEADER = RESONA_RGB(18, 21, 30);
static constexpr uint16_t COL_BORDER = RESONA_RGB(55, 68, 92);
static constexpr uint16_t COL_DARK   = RESONA_RGB(34, 40, 54);
static constexpr uint16_t COL_FOCUS  = RESONA_RGB(255, 200, 40);
static constexpr uint16_t COL_EDIT   = RESONA_RGB(60, 235, 140);
static constexpr uint16_t COL_CYAN   = RESONA_RGB(0, 220, 255);
static constexpr uint16_t COL_AMBER  = RESONA_RGB(255, 160, 20);
static constexpr uint16_t COL_RED    = RESONA_RGB(240, 55, 65);
static constexpr uint16_t COL_GREEN  = RESONA_RGB(50, 220, 110);
static constexpr uint16_t COL_WHITE    = RESONA_RGB(245, 248, 255);
static constexpr uint16_t COL_MUTED    = RESONA_RGB(130, 142, 165);
static constexpr uint16_t COL_DIM_GRAY = RESONA_RGB(95, 102, 116);
static constexpr uint16_t COL_TRACK    = RESONA_RGB(30, 36, 48);

struct AppState {
    const resona_platform *p;
    resona::Effects fx;
    uint32_t dsp_handle;
    bool dsp_ready;
    int dsp_error;
    uint32_t dsp_fault;

    WhammyStore store;
    uint8_t rf_preset_idx;

    float virtual_pedal;   // 0..127
    uint8_t midi_pedal;    // 0..127
    bool midi_override;    // true when last pedal change came from external MIDI CC
    float sent_pedal;      // last pedal value pushed to DSP
    bool enc2_held;
    bool has_ev_key;
    AutoPhase auto_phase;
    uint32_t auto_peak_until_ms;

    ScreenMode screen;
    FocusItem focus;
    bool editing;
    MenuRow menu_row;

    uint32_t now_ms;
    uint32_t last_pedal_ms;
    char toast[32];
    uint32_t toast_until_ms;
};

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static float clampf(float v, float lo, float hi)
{
    return v < lo ? lo : (v > hi ? hi : v);
}

static void set_toast(AppState *st, const char *msg, uint32_t duration_ms = 1400u)
{
    st->p->format(st->toast, sizeof(st->toast), "%s", msg);
    st->toast_until_ms = st->now_ms + duration_ms;
}

static void init_default_store(WhammyStore &s)
{
    memset(&s, 0, sizeof(s));
    s.magic = kStoreMagic;
    s.version = kStoreVersion;
    s.mode = MODE_UP_1OCT;
    s.mix = 100u;
    s.rise = RISE_FAST;
    s.fall = FALL_INSTANT;
    s.midi_cc = 68u;
    s.sw_mode = SW_AUTO;
}

static void save_store(AppState *st)
{
    if (!st->p->app_store_write) {
        return;
    }
    const uint32_t cap = st->p->app_store_size ? st->p->app_store_size() : 0u;
    if (cap >= sizeof(WhammyStore)) {
        st->p->app_store_write(0u, &st->store, sizeof(WhammyStore));
    }
}

static void load_store(AppState *st)
{
    const uint32_t cap = st->p->app_store_size ? st->p->app_store_size() : 0u;
    if (st->p->app_store_read && cap >= sizeof(WhammyStore)) {
        if (st->p->app_store_read(0u, &st->store, sizeof(WhammyStore)) == RESONA_OK &&
            st->store.magic == kStoreMagic &&
            st->store.version == kStoreVersion) {
            if (st->store.mode >= MODE_COUNT) st->store.mode = MODE_UP_1OCT;
            if (st->store.mix > 100u) st->store.mix = 100u;
            if (st->store.rise >= RISE_COUNT) st->store.rise = RISE_FAST;
            if (st->store.fall >= FALL_COUNT) st->store.fall = FALL_INSTANT;
            if (st->store.midi_cc > 127u) st->store.midi_cc = 68u;
            if (st->store.sw_mode >= SW_MODE_COUNT) st->store.sw_mode = SW_AUTO;
            return;
        }
    }
    init_default_store(st->store);
    save_store(st);
}

static uint8_t match_rf_preset(uint8_t rise, uint8_t fall)
{
    for (uint8_t i = 0u; i < 8u; ++i) {
        if (kRfPresets[i][0] == rise && kRfPresets[i][1] == fall) {
            return i;
        }
    }
    return 0u;
}

static float current_pedal_value(const AppState *st)
{
    return st->midi_override ? (float)st->midi_pedal : st->virtual_pedal;
}

static void update_rgb(AppState *st)
{
    if (!st->p->rgb_set) {
        return;
    }
    const float p = current_pedal_value(st);
    if (p < 2.5f) {
        resona_rgb_config c = resona_rgb_solid(180u, 20u, 30u, 80u);
        st->p->rgb_set(&c);
    } else {
        const float norm = clampf((p - 3.0f) / 124.0f, 0.0f, 1.0f);
        const uint8_t r = (uint8_t)(255.0f * norm);
        const uint8_t g = (uint8_t)(220.0f * (1.0f - norm * 0.5f));
        const uint8_t b = (uint8_t)(255.0f * (1.0f - norm * 0.3f));
        resona_rgb_config c = resona_rgb_solid(r, g, b, 210u);
        st->p->rgb_set(&c);
    }
}

static void sync_all_dsp_params(AppState *st)
{
    if (!st->dsp_ready) {
        return;
    }
    const float p = current_pedal_value(st);
    st->sent_pedal = p;
    st->fx.param(st->dsp_handle, P_PEDAL, p);
    st->fx.param(st->dsp_handle, P_MODE, (float)st->store.mode);
    st->fx.param(st->dsp_handle, P_MIX, (float)st->store.mix);
}

static void connect_dsp_pack(AppState *st)
{
    if (st->dsp_handle) {
        st->fx.clear_routes();
        st->fx.commit();
        st->fx.destroy(st->dsp_handle);
        st->dsp_handle = 0u;
    } else {
        st->dsp_error = st->fx.begin(st->p);
        if (st->dsp_error != RESONA_OK) {
            st->dsp_ready = false;
            return;
        }
    }
    st->dsp_ready = false;
    st->dsp_fault = 0u;
    st->fx.clear_error();
    st->dsp_handle = st->fx.pack(kPackId, kPackVersion);
    if (!st->dsp_handle && (st->fx.error() == RESONA_ERR_PACK_ID || st->fx.error() == RESONA_ERR_PACK_VERSION)) {
        st->fx.clear_error();
        st->dsp_handle = st->fx.pack(kPackId);
    }
    if (!st->dsp_handle) {
        st->dsp_error = st->fx.error();
        return;
    }
    st->fx.clear_routes();
    st->fx.connect(st->fx.Guitar, st->dsp_handle);
    st->fx.output(st->dsp_handle);
    st->fx.capture(st->dsp_handle);
    st->dsp_error = st->fx.commit();
    if (st->dsp_error == RESONA_OK) {
        st->fx.enable(st->dsp_handle, true);
        st->dsp_ready = true;
        sync_all_dsp_params(st);
    }
}

static void step_virtual_pedal(AppState *st, uint32_t now_ms)
{
    if (now_ms <= st->last_pedal_ms) {
        return;
    }
    uint32_t dt = now_ms - st->last_pedal_ms;
    st->last_pedal_ms = now_ms;
    if (dt > 100u) {
        dt = 100u;
    }

    if (st->midi_override) {
        return;
    }

    const float prev = st->virtual_pedal;
    if (st->enc2_held) {
        const float rise_ms = (float)kRiseMs[st->store.rise];
        st->virtual_pedal = clampf(st->virtual_pedal + 127.0f * ((float)dt / rise_ms), 0.0f, 127.0f);
    } else {
        const float fall_ms = (float)kFallMs[st->store.fall];
        st->virtual_pedal = clampf(st->virtual_pedal - 127.0f * ((float)dt / fall_ms), 0.0f, 127.0f);
    }

    if (st->virtual_pedal != prev) {
        if (st->dsp_ready) {
            st->fx.param(st->dsp_handle, P_PEDAL, st->virtual_pedal);
        }
        st->sent_pedal = st->virtual_pedal;
        update_rgb(st);
    }

    if (st->auto_phase != AUTO_IDLE && st->enc2_held) {
        if (st->auto_phase == AUTO_RISING && st->virtual_pedal >= 127.0f) {
            st->auto_phase = AUTO_PEAK_HOLD;
            st->auto_peak_until_ms = now_ms + 150u;
        } else if (st->auto_phase == AUTO_PEAK_HOLD && (int32_t)(now_ms - st->auto_peak_until_ms) >= 0) {
            st->enc2_held = false;
            st->auto_phase = AUTO_IDLE;
        }
    }
}

static void handle_midi(AppState *st, const uint8_t *data, uint32_t len)
{
    if (!data || len < 3u) {
        return;
    }
    const uint8_t status = data[0];
    if ((status & 0xF0u) != 0xB0u) {
        return;
    }
    const uint8_t cc = data[1] & 0x7Fu;
    const uint8_t val = data[2] & 0x7Fu;
    if (cc == st->store.midi_cc) {
        st->midi_override = true;
        st->midi_pedal = val;
        if (st->dsp_ready) {
            st->fx.param(st->dsp_handle, P_PEDAL, (float)val);
        }
        st->sent_pedal = (float)val;
        update_rgb(st);
    }
}

static void sync_input_policy(AppState *st)
{
    if (!st->p->input_config) {
        return;
    }
    st->p->input_config(RESONA_INPUT_SELECTOR, 0u);
    const uint32_t flags = (st->store.sw_mode == SW_MOMENTARY) ? 0u : RESONA_INPUT_PRESS_ON_DOWN;
    st->p->input_config(RESONA_INPUT_CUSTOMIZE, flags);
}

static void adjust_param(AppState *st, int delta)
{
    switch (st->focus) {
    case FOCUS_MODE: {
        int next = ((int)st->store.mode + delta) % (int)MODE_COUNT;
        if (next < 0) next += (int)MODE_COUNT;
        st->store.mode = (uint8_t)next;
        if (st->dsp_ready) {
            st->fx.param(st->dsp_handle, P_MODE, (float)st->store.mode);
        }
        break;
    }
    case FOCUS_MIX: {
        st->store.mix = (uint8_t)clampi((int)st->store.mix + delta * 2, 0, 100);
        if (st->dsp_ready) {
            st->fx.param(st->dsp_handle, P_MIX, (float)st->store.mix);
        }
        break;
    }
    case FOCUS_SW_MODE: {
        int next = ((int)st->store.sw_mode + delta) % (int)SW_MODE_COUNT;
        if (next < 0) next += (int)SW_MODE_COUNT;
        st->store.sw_mode = (uint8_t)next;
        st->enc2_held = false;
        st->auto_phase = AUTO_IDLE;
        sync_input_policy(st);
        break;
    }
    case FOCUS_RISE: {
        int next = clampi((int)st->store.rise + delta, 0, (int)RISE_COUNT - 1);
        st->store.rise = (uint8_t)next;
        st->rf_preset_idx = match_rf_preset(st->store.rise, st->store.fall);
        break;
    }
    case FOCUS_FALL: {
        int next = clampi((int)st->store.fall + delta, 0, (int)FALL_COUNT - 1);
        st->store.fall = (uint8_t)next;
        st->rf_preset_idx = match_rf_preset(st->store.rise, st->store.fall);
        break;
    }
    case FOCUS_MIDI_CC: {
        st->store.midi_cc = (uint8_t)clampi((int)st->store.midi_cc + delta, 0, 127);
        break;
    }
    default:
        break;
    }
}

static void handle_selector_event(AppState *st, const resona_event &ev)
{
    if (st->screen == SCR_MAIN) {
        if (ev.kind == RESONA_EVENT_TURN) {
            if (st->editing) {
                adjust_param(st, ev.value);
            } else {
                int next = ((int)st->focus + ev.value) % (int)FOCUS_COUNT;
                if (next < 0) next += (int)FOCUS_COUNT;
                st->focus = (FocusItem)next;
            }
        } else if (ev.kind == RESONA_EVENT_CLICK) {
            if (st->editing) {
                save_store(st);
                set_toast(st, "SAVED", 900u);
            }
            st->editing = !st->editing;
        } else if (ev.kind == RESONA_EVENT_LONG) {
            st->screen = SCR_MENU;
            st->menu_row = MENU_SAVE;
        }
    } else if (st->screen == SCR_MENU) {
        if (ev.kind == RESONA_EVENT_TURN) {
            int next = ((int)st->menu_row + ev.value) % (int)MENU_COUNT;
            if (next < 0) next += (int)MENU_COUNT;
            st->menu_row = (MenuRow)next;
        } else if (ev.kind == RESONA_EVENT_CLICK) {
            if (st->menu_row == MENU_SAVE) {
                save_store(st);
                set_toast(st, "SETTINGS SAVED");
                st->screen = SCR_MAIN;
            } else if (st->menu_row == MENU_RESET) {
                init_default_store(st->store);
                st->rf_preset_idx = match_rf_preset(st->store.rise, st->store.fall);
                st->enc2_held = false;
                st->auto_phase = AUTO_IDLE;
                sync_input_policy(st);
                save_store(st);
                sync_all_dsp_params(st);
                set_toast(st, "RESET TO DEFAULT");
                st->screen = SCR_MAIN;
            } else {
                st->screen = SCR_MAIN;
            }
        } else if (ev.kind == RESONA_EVENT_LONG) {
            st->screen = SCR_MAIN;
        }
    }
}

static void draw_rect_outline(const resona_ui *ui, int32_t x, int32_t y, int32_t w, int32_t h, uint16_t col)
{
    ui->rect(ui->ctx, x, y, w, 1, col);
    ui->rect(ui->ctx, x, y + h - 1, w, 1, col);
    ui->rect(ui->ctx, x, y, 1, h, col);
    ui->rect(ui->ctx, x + w - 1, y, 1, h, col);
}

static void draw_meter(const resona_ui *ui, int32_t x, int32_t y, const char *lbl, uint8_t lvl)
{
    ui->text(ui->ctx, x, y + 1, 1, COL_MUTED, lbl);
    const int32_t bx = x + 20;
    for (uint32_t i = 0u; i < 9u; ++i) {
        uint16_t col = COL_DARK;
        if (i < lvl) {
            col = (i >= 7u) ? COL_RED : (i >= 5u ? COL_AMBER : COL_GREEN);
        }
        ui->rect(ui->ctx, bx + (int32_t)i * 5, y + 1, 4, 6, col);
    }
}

static void draw_param_box(const resona_ui *ui, int32_t x, int32_t y, int32_t w, int32_t h,
                           const char *label, const char *val, bool selected, bool editing, uint16_t val_col)
{
    ui->rect(ui->ctx, x, y, w, h, selected ? COL_DARK : COL_PANEL);
    const uint16_t border_col = selected ? (editing ? COL_EDIT : COL_FOCUS) : COL_BORDER;
    draw_rect_outline(ui, x, y, w, h, border_col);
    if (selected) {
        draw_rect_outline(ui, x + 1, y + 1, w - 2, h - 2, border_col);
    }
    ui->text(ui->ctx, x + 4, y + 5, 1, COL_MUTED, label);
    int32_t vlen = 0;
    while (val && val[vlen] != '\0') ++vlen;
    int32_t vx = x + w - 4 - vlen * 6;
    if (vx < x + 30) vx = x + 30;
    ui->text(ui->ctx, vx, y + 5, 1, selected ? (editing ? COL_EDIT : COL_WHITE) : val_col, val);
}

static void draw_main_screen(AppState *st, const resona_ui *ui)
{
    char buf[48];
    const float pedal = current_pedal_value(st);
    const int cc_int = clampi((int)(pedal + 0.5f), 0, 127);
    const bool active = (cc_int >= 3);
    const float norm = active ? clampf((pedal - 3.0f) / 124.0f, 0.0f, 1.0f) : 0.0f;
    const uint32_t pct = (uint32_t)(norm * 100.0f + 0.5f);
    const float semi = kModeMaxSemi[st->store.mode] * norm;
    const uint16_t meter_col = active ? COL_WHITE : COL_DIM_GRAY;

    // 1. Header bar (Y: 0..22)
    ui->rect(ui->ctx, 0, 0, 320, 22, COL_HEADER);
    ui->rect(ui->ctx, 0, 22, 320, 1, COL_BORDER);
    ui->text(ui->ctx, 8, 4, 2, COL_WHITE, "ITG WHAMMY");

    // Status badge
    ui->rect(ui->ctx, 138, 3, 56, 16, active ? COL_WHITE : COL_DARK);
    draw_rect_outline(ui, 138, 3, 56, 16, active ? COL_WHITE : COL_BORDER);
    ui->text(ui->ctx, 148, 7, 1, active ? COL_BG : COL_DIM_GRAY, active ? "ACTIVE" : "BYPASS");

    // IN / OUT meters
    uint8_t in_m = 0u, out_m = 0u, cpu_m = 0u;
    if (st->p->meters) {
        st->p->meters(&in_m, &out_m, &cpu_m);
    }
    draw_meter(ui, 248, 2, "IN", in_m);
    draw_meter(ui, 248, 12, "OUT", out_m);

    // 2. Large Trapezoid Pedal Meter Box (X: 6..314, Y: 25..112)
    ui->rect(ui->ctx, 6, 25, 308, 87, COL_BG);
    draw_rect_outline(ui, 6, 25, 308, 87, active ? COL_WHITE : COL_BORDER);

    // Left: Big Digital CC Value (0..2: dim gray, >=3: white)
    st->p->format(buf, sizeof(buf), "%3u", (unsigned)cc_int);
    ui->text(ui->ctx, 14, 31, 4, meter_col, buf);

    // Top Center: Centered Mode label (UP +1 / UP +2 / DN -1 / DN -2)
    const char *mshort = kModeShortNames[st->store.mode];
    int32_t mlen = 0;
    while (mshort[mlen] != '\0') ++mlen;
    const int32_t mx = 160 - (mlen * 18) / 2;
    ui->text(ui->ctx, mx, 30, 3, active ? COL_WHITE : COL_MUTED, mshort);

    // Top Right: Semitone shift + %
    const int semi_tenths = (int)(semi * 10.0f + (semi >= 0.0f ? 0.5f : -0.5f));
    const int semi_abs = semi_tenths < 0 ? -semi_tenths : semi_tenths;
    const char *semi_sign = (semi_tenths > 0) ? "+" : (semi_tenths < 0 ? "-" : " ");
    st->p->format(buf, sizeof(buf), "%s%d.%dST %3u%%", semi_sign, semi_abs / 10, semi_abs % 10, (unsigned)pct);
    ui->text(ui->ctx, 224, 37, 1, active ? COL_WHITE : COL_MUTED, buf);

    // Trapezoid climbing vertical-bar meter (42 bars, bottom aligned at Y=107)
    static constexpr int32_t kNumBars = 42;
    static constexpr int32_t kRampBars = 26;
    static constexpr int32_t kBarX0 = 14;
    static constexpr int32_t kBarW = 5;
    static constexpr int32_t kBarStep = 7;
    static constexpr int32_t kBarBot = 108;
    const int32_t fill_bars = (cc_int <= 0) ? 0 : clampi((cc_int * kNumBars + 63) / 127, 1, kNumBars);

    for (int32_t i = 0; i < kNumBars; ++i) {
        const int32_t h = (i < kRampBars) ? (10 + (42 * i) / (kRampBars - 1)) : 52;
        const int32_t bx = kBarX0 + i * kBarStep;
        const int32_t by = kBarBot - h;
        const uint16_t bcol = (i < fill_bars) ? meter_col : COL_TRACK;
        ui->rect(ui->ctx, bx, by, kBarW, h, bcol);
    }

    // 3. Lower 2x3 Parameter Grid (Y: 115..153, 100x18 each)
    // Row 0 (Y: 115): MODE | TOE | HEEL
    draw_param_box(ui, 6, 115, 100, 18, "MODE", kModeNames[st->store.mode],
                   st->focus == FOCUS_MODE, st->editing, COL_WHITE);
    draw_param_box(ui, 110, 115, 100, 18, "TOE", kRiseNames[st->store.rise],
                   st->focus == FOCUS_RISE, st->editing, COL_WHITE);
    draw_param_box(ui, 214, 115, 100, 18, "HEEL", kFallNames[st->store.fall],
                   st->focus == FOCUS_FALL, st->editing, COL_WHITE);

    // Row 1 (Y: 135): MIX | SW | MIDI CC
    st->p->format(buf, sizeof(buf), "%u%%", (unsigned)st->store.mix);
    draw_param_box(ui, 6, 135, 100, 18, "MIX", buf,
                   st->focus == FOCUS_MIX, st->editing, COL_WHITE);
    draw_param_box(ui, 110, 135, 100, 18, "SW", kSwModeNames[st->store.sw_mode],
                   st->focus == FOCUS_SW_MODE, st->editing, COL_GREEN);
    st->p->format(buf, sizeof(buf), "CC #%u", (unsigned)st->store.midi_cc);
    draw_param_box(ui, 214, 135, 100, 18, "MIDI CC", buf,
                   st->focus == FOCUS_MIDI_CC, st->editing, COL_AMBER);

    // 4. Footer bar (Y: 156..172)
    ui->rect(ui->ctx, 0, 156, 320, 16, COL_HEADER);
    ui->rect(ui->ctx, 0, 156, 320, 1, COL_BORDER);

    if (!st->dsp_ready && st->dsp_error != RESONA_ERR_UNSUPPORTED) {
        ui->rect(ui->ctx, 4, 157, 312, 14, COL_RED);
        if (st->dsp_error == RESONA_ERR_PACK_AMBIGUOUS) {
            ui->text(ui->ctx, 56, 160, 1, COL_WHITE, "DUPLICATE DSP! DELETE OLD PACK");
        } else if (st->dsp_error == RESONA_ERR_PACK_VERSION) {
            ui->text(ui->ctx, 70, 160, 1, COL_WHITE, "UPDATE ITG WHAMMY DSP TO 0.5.0");
        } else if (st->dsp_error == RESONA_ERR_PACK_ID) {
            ui->text(ui->ctx, 94, 160, 1, COL_WHITE, "INSTALL ITG WHAMMY DSP");
        } else {
            st->p->format(buf, sizeof(buf), "DSP LOAD ERR: %d", st->dsp_error);
            ui->text(ui->ctx, 88, 160, 1, COL_WHITE, buf);
        }
    } else if (st->dsp_fault != 0u) {
        ui->rect(ui->ctx, 4, 157, 312, 14, COL_RED);
        st->p->format(buf, sizeof(buf), "DSP FAULT: %u", (unsigned)st->dsp_fault);
        ui->text(ui->ctx, 100, 160, 1, COL_WHITE, buf);
    } else if (st->now_ms < st->toast_until_ms) {
        ui->text(ui->ctx, 10, 160, 1, COL_GREEN, st->toast);
    } else {
        st->p->format(buf, sizeof(buf), "ENC2: %s   SEL:EDIT/MENU", kRfPresetLabels[st->rf_preset_idx]);
        ui->text(ui->ctx, 8, 160, 1, COL_MUTED, buf);
    }
}

static void draw_menu_screen(AppState *st, const resona_ui *ui)
{
    ui->rect(ui->ctx, 0, 0, 320, 26, COL_HEADER);
    ui->text(ui->ctx, 10, 6, 2, COL_CYAN, "ITG WHAMMY SETTINGS");
    ui->rect(ui->ctx, 0, 26, 320, 1, COL_BORDER);

    const char *labels[MENU_COUNT] = {
        "SAVE CURRENT SETTINGS",
        "RESET TO DEFAULTS",
        "BACK TO PLAY",
    };

    for (uint32_t i = 0u; i < MENU_COUNT; ++i) {
        const int32_t y = 44 + (int32_t)i * 28;
        const bool sel = ((uint32_t)st->menu_row == i);
        ui->rect(ui->ctx, 20, y, 280, 22, sel ? COL_DARK : COL_PANEL);
        draw_rect_outline(ui, 20, y, 280, 22, sel ? COL_FOCUS : COL_BORDER);
        ui->text(ui->ctx, 34, y + 7, 1, sel ? COL_WHITE : COL_MUTED, labels[i]);
    }
}

static int app_init(void *state, const resona_platform *p)
{
    AppState *st = static_cast<AppState *>(state);
    memset(st, 0, sizeof(*st));
    st->p = p;
    const int splash = resona_startup_splash_apply(p, kItgSplash, sizeof kItgSplash);
    if (splash < 0 && splash != RESONA_ERR_UNSUPPORTED && p && p->log) {
        p->log("ITG Splash: boot animation could not be saved");
    }

    load_store(st);
    st->rf_preset_idx = match_rf_preset(st->store.rise, st->store.fall);
    sync_input_policy(st);
    connect_dsp_pack(st);
    update_rgb(st);

    if (p->timer_start) {
        p->timer_start(kTimerPedalId, kTimerPedalMs, 0u);
    }
    return RESONA_OK;
}

static void app_event(void *state, const resona_app_event *e)
{
    AppState *st = static_cast<AppState *>(state);
    st->now_ms = e->time_ms;

    switch (e->kind) {
    case RESONA_APP_EV_TIMER:
        if (e->u.timer.id == kTimerPedalId) {
            step_virtual_pedal(st, e->time_ms);
        }
        break;

    case RESONA_APP_EV_INPUT:
        if (e->u.input.input == RESONA_INPUT_SELECTOR) {
            handle_selector_event(st, e->u.input);
        } else if (e->u.input.input == RESONA_INPUT_CUSTOMIZE) {
            if (e->u.input.kind == RESONA_EVENT_TURN) {
                int next = ((int)st->rf_preset_idx + e->u.input.value) % 8;
                if (next < 0) next += 8;
                st->rf_preset_idx = (uint8_t)next;
                st->store.rise = kRfPresets[st->rf_preset_idx][0];
                st->store.fall = kRfPresets[st->rf_preset_idx][1];
                save_store(st);
                set_toast(st, kRfPresetLabels[st->rf_preset_idx], 1000u);
            } else if (!st->has_ev_key &&
                       (e->u.input.kind == RESONA_EVENT_CLICK || e->u.input.kind == RESONA_EVENT_LONG)) {
                st->midi_override = false;
                if (st->store.sw_mode == SW_TOGGLE) {
                    st->enc2_held = !st->enc2_held;
                    st->auto_phase = AUTO_IDLE;
                } else if (st->store.sw_mode == SW_AUTO) {
                    st->enc2_held = true;
                    st->auto_phase = AUTO_RISING;
                } else {
                    // SW_MOMENTARY without EV_KEY release event from firmware: run one-shot auto fallback + notify
                    st->enc2_held = true;
                    st->auto_phase = AUTO_RISING;
                    set_toast(st, "NO EV_KEY: AUTO FALLBACK", 1200u);
                }
                st->last_pedal_ms = st->now_ms;
            }
        }
        break;

    case RESONA_APP_EV_KEY:
        if (e->u.key.key >= 1u) {
            st->has_ev_key = true;
            if (st->store.sw_mode == SW_MOMENTARY) {
                st->auto_phase = AUTO_IDLE;
                if (e->u.key.down) {
                    st->midi_override = false;
                    st->enc2_held = true;
                } else {
                    st->enc2_held = false;
                }
                st->last_pedal_ms = st->now_ms;
            } else if (e->u.key.down) {
                st->midi_override = false;
                if (st->store.sw_mode == SW_TOGGLE) {
                    st->auto_phase = AUTO_IDLE;
                    st->enc2_held = !st->enc2_held;
                } else {  // SW_AUTO
                    st->enc2_held = true;
                    st->auto_phase = AUTO_RISING;
                }
                st->last_pedal_ms = st->now_ms;
            }
        }
        break;

    case RESONA_APP_EV_MIDI:
        handle_midi(st, e->u.midi.data, e->u.midi.len);
        break;

    case RESONA_APP_EV_CHANGED:
        if (e->u.changed.what == RESONA_CHANGED_MODELS) {
            connect_dsp_pack(st);
        }
        break;

    case RESONA_APP_EV_AUDIO:
        if (st->dsp_ready) {
            sync_all_dsp_params(st);
        }
        break;

    default:
        break;
    }
}

static void app_frame(void *state, uint32_t ms)
{
    AppState *st = static_cast<AppState *>(state);
    st->now_ms = ms;
    step_virtual_pedal(st, ms);

    if (st->dsp_ready) {
        resona_effect_info info;
        if (st->fx.info(st->dsp_handle, &info) == RESONA_OK) {
            st->dsp_fault = info.fault;
        }
        if (st->dsp_fault == 0u) {
            resona_effects_status eff_st;
            if (st->fx.status(&eff_st) == RESONA_OK && eff_st.faults != 0u) {
                st->dsp_fault = eff_st.faults;
            }
        }
    }

    resona_ui *ui = st->p->screen_begin(nullptr, nullptr);
    if (!ui) {
        return;
    }

    ui->clear(ui->ctx, COL_BG);
    if (st->screen == SCR_MAIN) {
        draw_main_screen(st, ui);
    } else {
        draw_menu_screen(st, ui);
    }
    st->p->screen_present(0, 0, 320, 172);
}

const resona_app kApp = {
    RESONA_PLATFORM_VERSION,
    sizeof(resona_app),
    "org.itg.whammy-box",
    "ITG Whammy",
    "0.5.2",
    sizeof(AppState),
    16384u,
    app_init,
    app_event,
    app_frame,
};

}  // namespace

extern "C" RESONA_EXPORT const resona_app *resona_app_get(void)
{
    return &kApp;
}
