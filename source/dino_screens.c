/*
 * Screens: boot animation ("No internet"), title menu, the game (with
 * pause and game over), settings, leaderboard and help.
 *
 * The title screen is the original's waiting state: the T-Rex stands at
 * the left edge on a short piece of ground and blinks. PLAY (or Up, like
 * the space bar) makes it jump - and exactly as in Chrome the world opens
 * up after the first landing.
 */
#include "dino.h"

/* ---------- Boot timeline (ms) ---------- */

#define BOOT_WIFI_END 1150
#define BOOT_FAIL_END 1500
#define BOOT_TYPE0 1750
#define BOOT_TYPE_MS 32
#define BOOT_OUT0 2900
#define BOOT_OUT_MS 700
#define BOOT_END (BOOT_OUT0 + BOOT_OUT_MS + 350)

#define TITLE_FADE_MS 260.0f
#define LIST_Y 14
#define LIST_ROW 12
#define LIST_VISIBLE 4

/* ---------- Icons (row bitmaps, bit (w-1) = leftmost pixel) ---------- */

static const uint16_t ICON_GEAR[9] =
    {0x054, 0x0FE, 0x07C, 0x1C7, 0x0C6, 0x1C7, 0x07C, 0x0FE, 0x054};
static const uint16_t ICON_TROPHY[9] =
    {0x1FF, 0x17D, 0x17D, 0x0FE, 0x07C, 0x038, 0x010, 0x038, 0x07C};
static const uint16_t ICON_HELP[9] =
    {0x07C, 0x0C6, 0x006, 0x00C, 0x018, 0x018, 0x000, 0x018, 0x018};
static const uint16_t ICON_PLAY[7] = {0x8, 0xC, 0xE, 0xF, 0xE, 0xC, 0x8};
static const uint16_t ICON_BACK[7] = {0x20, 0x60, 0xFE, 0x61, 0x21, 0x01, 0x1E};

typedef enum {
    TitlePlay,
    TitleSettings,
    TitleScores,
    TitleHelp,
    TitleCount,
} TitleItem;

/* ---------- Helpers ---------- */

static bool dark(App* app) {
    return app->save.dark;
}

static Color fg(App* app) {
    return dark(app) ? ColorWhite : ColorBlack;
}

static Color bg(App* app) {
    return dark(app) ? ColorBlack : ColorWhite;
}

static int js_lround(float v) {
    return (int)floorf(v + 0.5f);
}

static float clamp01(float v) {
    return v < 0 ? 0 : (v > 1 ? 1 : v);
}

static float ease_out_cubic(float t) {
    t = clamp01(t);
    return 1 - (1 - t) * (1 - t) * (1 - t);
}

static float ease_in_out(float t) {
    t = clamp01(t);
    return t < 0.5f ? 4 * t * t * t : 1 - powf(-2 * t + 2, 3) / 2;
}

static void draw_icon(Canvas* c, int x, int y, const uint16_t* rows, int w, int h) {
    for(int r = 0; r < h; r++) {
        for(int col = 0; col < w; col++) {
            if(rows[r] & (1u << (w - 1 - col))) canvas_draw_dot(c, x + col, y + r);
        }
    }
}

/* text with a 1 px outline in the background colour - readable over anything */
static void halo_text(Canvas* c, int x, int y, Align h, Align v, const char* s, Color f, Color b) {
    canvas_set_color(c, b);
    for(int dy = -1; dy <= 1; dy++) {
        for(int dx = -1; dx <= 1; dx++) {
            if(dx || dy) canvas_draw_str_aligned(c, x + dx, y + dy, h, v, s);
        }
    }
    canvas_set_color(c, f);
    canvas_draw_str_aligned(c, x, y, h, v, s);
}

static void panel(Canvas* c, int x, int y, int w, int h, Color f, Color b) {
    canvas_set_color(c, b);
    canvas_draw_rbox(c, x, y, w, h, 3);
    canvas_set_color(c, f);
    canvas_draw_rframe(c, x, y, w, h, 3);
}

static void scrollbar(Canvas* c, int x, int y, int h, int pos, int total, int visible, Color f) {
    if(total <= visible) return;
    canvas_set_color(c, f);
    for(int yy = y; yy < y + h; yy += 2) canvas_draw_dot(c, x + 1, yy);
    int th = h * visible / total;
    if(th < 4) th = 4;
    int ty = y + (h - th) * pos / (total - visible);
    canvas_draw_box(c, x, ty, 3, th);
}

static void clear_bg(App* app, Canvas* c) {
    if(dark(app)) {
        canvas_set_color(c, ColorBlack);
        canvas_draw_box(c, 0, 0, 128, 64);
    }
}

static void fresh_game(App* app) {
    game_init(&app->game, app->save.dark, furi_hal_random_get());
}

/* ---------- Title pieces (also faded out when the run starts) ---------- */

static void draw_title_fb(App* app) {
    char buf[16];
    bool ink = !dark(app);
    uint8_t* fb = app->fb;
    int w = fb_text_width("DINO", 0, 2);
    fb_text(fb, 76 - w / 2, 3, "DINO", 0, 2, ink);
    w = fb_text_width("RUNNER", 7, 1);
    fb_text(fb, 76 - w / 2 + 1, 20, "RUNNER", 7, 1, ink);
    snprintf(buf, sizeof(buf), "HI %05lu", (unsigned long)store_best(app));
    w = fb_text_width(buf, 6, 1);
    fb_text(fb, 76 - w / 2, 31, buf, 6, 1, ink);
}

static void draw_title_bar(App* app, Canvas* c, int bar_y) {
    Color f = fg(app), b = bg(app);
    static const struct {
        int x, w;
    } btn[TitleCount] = {{26, 46}, {74, 16}, {92, 16}, {110, 16}};
    canvas_set_color(c, b);
    canvas_draw_box(c, 25, bar_y - 1, 103, 64 - bar_y + 1);
    for(int i = 0; i < TitleCount; i++) {
        bool sel = app->title_sel == i;
        int x = btn[i].x, w = btn[i].w, y = bar_y;
        canvas_set_color(c, f);
        if(sel)
            canvas_draw_rbox(c, x, y, w, 13, 3);
        else
            canvas_draw_rframe(c, x, y, w, 13, 3);
        canvas_set_color(c, sel ? b : f);
        int cx = x + w / 2;
        if(i == TitlePlay) {
            canvas_set_font(c, FontPrimary);
            int tw = canvas_string_width(c, "PLAY");
            int sx = cx - (tw + 8) / 2;
            draw_icon(c, sx, y + 3, ICON_PLAY, 4, 7);
            canvas_draw_str(c, sx + 8, y + 10, "PLAY");
        } else {
            const uint16_t* ic = i == TitleSettings ? ICON_GEAR :
                                 i == TitleScores   ? ICON_TROPHY :
                                                      ICON_HELP;
            draw_icon(c, cx - 4, y + 2, ic, 9, 9);
        }
    }
}

/* ---------- Boot animation ---------- */

static void wifi_arc(Canvas* c, int cx, int cy, int r) {
    for(int a = 40; a <= 140; a += 3) {
        float rad = (float)a * 3.14159265f / 180.0f;
        for(int k = 0; k < 2; k++) {
            int x = cx + (int)js_lround((float)(r + k) * cosf(rad));
            int y = cy - (int)js_lround((float)(r + k) * sinf(rad));
            canvas_draw_dot(c, x, y);
        }
    }
}

static void boot_update(App* app) {
    uint32_t t = app->screen_t;
    for(uint8_t k = 0; k < 6; k++) {
        uint32_t at = 120 + k * 170;
        if(!(app->boot_fired & (1 << k)) && t >= at && at < BOOT_WIFI_END) {
            app->boot_fired |= (uint8_t)(1 << k);
            fx_boot_tick(app, k);
        }
    }
    if(!(app->boot_fired & 0x40) && t >= BOOT_WIFI_END) {
        app->boot_fired |= 0x40;
        fx_boot_fail(app);
    }
    if(t >= BOOT_END) screens_enter(app, ScrTitle, false);
}

static void boot_draw(App* app, Canvas* c) {
    uint32_t t = app->screen_t;
    Color f = fg(app), b = bg(app);
    clear_bg(app, c);
    canvas_set_color(c, f);

    if(t < BOOT_FAIL_END) {
        /* searching for a network ... and failing */
        int cx = 64, cy = 30;
        bool fail = t >= BOOT_WIFI_END;
        int lit = fail ? 3 : (int)((t / 170) % 4);
        canvas_draw_disc(c, cx, cy, 2);
        if(lit >= 1 || fail) wifi_arc(c, cx, cy, 6);
        if(lit >= 2 || fail) wifi_arc(c, cx, cy, 11);
        if(lit >= 3 || fail) wifi_arc(c, cx, cy, 16);
        canvas_set_font(c, FontSecondary);
        if(!fail) {
            static const char* dots[] = {"Connecting", "Connecting.", "Connecting..", "Connecting..."};
            int w = canvas_string_width(c, "Connecting...");
            canvas_draw_str(c, 64 - w / 2, 46, dots[(t / 250) % 4]);
        } else {
            if(((t - BOOT_WIFI_END) / 90) % 2 == 0) {
                canvas_set_color(c, b);
                canvas_draw_box(c, cx + 9, cy - 5, 9, 9);
                canvas_set_color(c, f);
                canvas_draw_line(c, cx + 10, cy - 4, cx + 16, cy + 2);
                canvas_draw_line(c, cx + 16, cy - 4, cx + 10, cy + 2);
                canvas_draw_line(c, cx + 11, cy - 4, cx + 17, cy + 2);
                canvas_draw_line(c, cx + 17, cy - 4, cx + 11, cy + 2);
            }
            canvas_draw_str_aligned(c, 64, 46, AlignCenter, AlignBottom, "No connection");
        }
        return;
    }

    /* the Chrome error page: first the text fades, then the dino walks
     * down to its spot on the ground of the title screen */
    float out = clamp01(((float)t - BOOT_OUT0) / BOOT_OUT_MS);
    float text_fade = clamp01(out * 2.0f);
    float mv = ease_in_out(clamp01(out * 2.0f - 1.0f));
    int dx = js_lround(6.0f + (0.0f - 6.0f) * mv);
    int dy = js_lround(4.0f + (42.0f - 4.0f) * mv);

    fb_clear(app->fb, false);
    fb_sprite(app->fb, &SPR_TREX_STAND, dx, dy, 128, 16);
    if(mv > 0) {
        int gy = (int)floorf((HORIZON_Y - VIEW_CROP) / 2.0f);
        fb_sprite(app->fb, &SPR_HORIZON0, 0, gy, (int)(22.0f * mv), 16);
    }
    if(dark(app)) fb_invert(app->fb, 16);
    render_blit(c, app->fb);

    if(text_fade < 1.0f) {
        canvas_set_color(c, f);
        canvas_set_font(c, FontPrimary);
        canvas_draw_str(c, 34, 13, "No internet");
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 34, 23, "Try reconnecting");
        canvas_draw_str(c, 34, 31, "to Wi-Fi.");

        const char* err = "ERR_INTERNET_DISCONNECTED";
        int n = t < BOOT_TYPE0 ? 0 : (int)((t - BOOT_TYPE0) / BOOT_TYPE_MS);
        int len = (int)strlen(err);
        if(n > len) n = len;
        char buf[32];
        memcpy(buf, err, n);
        buf[n] = 0;
        canvas_draw_str(c, 2, 46, buf);
        if(n < len && t >= BOOT_TYPE0 && (t / 200) % 2 == 0) {
            int w = canvas_string_width(c, buf);
            canvas_draw_box(c, 3 + w, 40, 3, 7);
        }
        if(text_fade > 0) {
            uint8_t lvl = (uint8_t)(16.0f * text_fade);
            render_fade(c, 30, 0, 98, 36, lvl, b == ColorBlack);
            render_fade(c, 0, 38, 128, 10, lvl, b == ColorBlack);
        }
    }
    if(t >= BOOT_OUT0 + BOOT_OUT_MS) {
        /* title UI slides in */
        float k = ease_out_cubic(((float)t - BOOT_OUT0 - BOOT_OUT_MS) / 350.0f);
        canvas_set_color(c, f);
        int bar_y = 49 + (int)((1 - k) * 16);
        draw_title_bar(app, c, bar_y);
    }
}

/* ---------- Title ---------- */

static void title_draw(App* app, Canvas* c) {
    render_game(app->fb, &app->game, 0, false, false);
    draw_title_fb(app);
    render_blit(c, app->fb);
    draw_title_bar(app, c, 49);
}

static void start_run(App* app) {
    /* the first press of the original: the T-Rex hops, then the world opens */
    app->paused = false;
    app->game_over_handled = false;
    app->new_rank = -1;
    app->title_fade = 1.0f;
    app->run_start_ms = (uint32_t)app->game.clock;
    game_jump_down(&app->game);
    game_jump_up(&app->game);
    screens_enter(app, ScrGame, false);
}

static void title_input(App* app, const InputEvent* ev) {
    if(ev->key == InputKeyUp && ev->type == InputTypePress) {
        fx_select(app);
        app->title_sel = TitlePlay;
        start_run(app);
        return;
    }
    if(ev->type != InputTypeShort && ev->type != InputTypeRepeat) return;
    switch(ev->key) {
    case InputKeyLeft:
        app->title_sel = (app->title_sel + TitleCount - 1) % TitleCount;
        fx_nav(app);
        break;
    case InputKeyRight:
        app->title_sel = (app->title_sel + 1) % TitleCount;
        fx_nav(app);
        break;
    case InputKeyOk:
        if(ev->type != InputTypeShort) break;
        if(app->title_sel == TitlePlay) {
            start_run(app);
        } else {
            fx_select(app);
            if(app->title_sel == TitleSettings) {
                app->set_sel = 0;
                app->set_top = 0;
                app->confirm = false;
                screens_enter(app, ScrSettings, true);
            } else if(app->title_sel == TitleScores) {
                app->scores_tab = 0;
                app->scores_top = 0;
                screens_enter(app, ScrScores, true);
            } else {
                app->help_page = 0;
                screens_enter(app, ScrHelp, true);
            }
        }
        break;
    case InputKeyBack:
        if(ev->type == InputTypeShort) app->running = false;
        break;
    default:
        break;
    }
}

/* ---------- Game ---------- */

static void handle_events(App* app) {
    Game* g = &app->game;
    uint8_t ev = g->events;
    g->events = 0;
    if(!ev) return;
    if(ev & EV_HIT) {
        uint32_t score = game_score(g);
        SaveData* s = &app->save;
        s->games++;
        s->total_score += score;
        s->jumps += g->jumps;
        s->ducks += g->ducks;
        s->play_seconds += (uint32_t)((g->clock - (float)app->run_start_ms) / 1000.0f);
        app->new_rank = (int8_t)store_add_score(app, score);
        store_save(app);
        fx_hit(app);
        app->game_over_handled = true;
        return;
    }
    if(ev & EV_SCORE) fx_score(app);
    if(ev & EV_NIGHT) fx_night(app);
    if(ev & EV_JUMP) fx_jump(app);
}

static void draw_pause(App* app, Canvas* c) {
    Color f = fg(app), b = bg(app);
    render_fade(c, 0, 0, 128, 64, 8, b == ColorBlack);
    panel(c, 26, 5, 76, 54, f, b);
    canvas_set_color(c, f);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str_aligned(c, 64, 15, AlignCenter, AlignBottom, "PAUSED");
    canvas_draw_line(c, 34, 18, 94, 18);
    static const char* items[] = {"Resume", "Restart", "Menu"};
    canvas_set_font(c, FontSecondary);
    for(int i = 0; i < 3; i++) {
        int y = 21 + i * 12;
        if(app->pause_sel == i) {
            canvas_set_color(c, f);
            canvas_draw_rbox(c, 31, y, 66, 11, 2);
            canvas_set_color(c, b);
        } else {
            canvas_set_color(c, f);
        }
        canvas_draw_str_aligned(c, 64, y + 2, AlignCenter, AlignTop, items[i]);
    }
}

static void game_draw(App* app, Canvas* c) {
    Game* g = &app->game;
    bool over = g->crashed;
    uint32_t best = store_best(app);
    render_game(app->fb, g, best, true, over);

    if(app->title_fade > 0) {
        /* the title text dissolves while the dino takes its first hop */
        draw_title_fb(app);
    }
    render_blit(c, app->fb);
    if(app->title_fade > 0) {
        draw_title_bar(app, c, 49 + (int)((1 - app->title_fade) * 16));
        uint8_t lvl = (uint8_t)(16 * (1 - app->title_fade));
        render_fade(c, 24, 0, 104, 64, lvl, bg(app) == ColorBlack);
    }

    if(over) {
        /* colours follow the (possibly inverted) scene */
        bool inv = game_invert_level(g) >= 0.5f;
        Color f = inv ? ColorWhite : ColorBlack;
        canvas_set_color(c, f);
        draw_icon(c, 1, 1, ICON_BACK, 8, 7);
        canvas_set_font(c, FontSecondary);
        canvas_draw_str(c, 12, 7, "Menu");
        if(app->new_rank >= 0) {
            char buf[24];
            if(app->new_rank == 0)
                snprintf(buf, sizeof(buf), "NEW HIGH SCORE!");
            else
                snprintf(buf, sizeof(buf), "#%d IN YOUR TOP 10", app->new_rank + 1);
            if(((uint32_t)(g->clock - g->crash_clock) / 400) % 4 != 3) {
                halo_text(c, 64, 56, AlignCenter, AlignBottom, buf, f, inv ? ColorBlack : ColorWhite);
            }
        }
    }
    if(app->paused) draw_pause(app, c);
}

static void game_input(App* app, const InputEvent* ev) {
    Game* g = &app->game;

    if(app->paused) {
        if(ev->type != InputTypeShort && ev->type != InputTypeRepeat) return;
        if(ev->key == InputKeyUp) {
            app->pause_sel = (app->pause_sel + 2) % 3;
            fx_nav(app);
        } else if(ev->key == InputKeyDown) {
            app->pause_sel = (app->pause_sel + 1) % 3;
            fx_nav(app);
        } else if(ev->key == InputKeyBack && ev->type == InputTypeShort) {
            app->paused = false;
            fx_back(app);
        } else if(ev->key == InputKeyOk && ev->type == InputTypeShort) {
            fx_select(app);
            app->paused = false;
            if(app->pause_sel == 1) {
                game_restart(g);
                app->new_rank = -1;
                app->game_over_handled = false;
                app->run_start_ms = (uint32_t)g->clock;
            } else if(app->pause_sel == 2) {
                fresh_game(app);
                screens_enter(app, ScrTitle, true);
            }
        }
        return;
    }

    bool jump_key = ev->key == InputKeyOk || ev->key == InputKeyUp;
    if(g->crashed) {
        if(jump_key && ev->type == InputTypeRelease &&
           g->clock - g->crash_clock >= CFG_GAMEOVER_CLEAR_TIME) {
            game_restart(g);
            app->new_rank = -1;
            app->game_over_handled = false;
            app->run_start_ms = (uint32_t)g->clock;
        } else if(ev->key == InputKeyBack && ev->type == InputTypeShort) {
            fx_back(app);
            fresh_game(app);
            screens_enter(app, ScrTitle, true);
        } else if(ev->key == InputKeyDown && ev->type == InputTypeRelease) {
            game_duck_up(g);
        }
        return;
    }

    if(ev->key == InputKeyBack) {
        if(ev->type == InputTypeShort && g->activated) {
            app->paused = true;
            app->pause_sel = 0;
            game_duck_up(g);
            fx_pause(app);
        }
        return;
    }
    if(jump_key) {
        if(ev->type == InputTypePress) game_jump_down(g);
        if(ev->type == InputTypeRelease) game_jump_up(g);
    } else if(ev->key == InputKeyDown) {
        if(ev->type == InputTypePress) game_duck_down(g);
        if(ev->type == InputTypeRelease) game_duck_up(g);
    }
    handle_events(app);
}

/* ---------- Settings ---------- */

typedef enum {
    SetSound,
    SetVolume,
    SetVibro,
    SetLed,
    SetTheme,
    SetIntro,
    SetReset,
    SetCount,
} SetItem;

static void draw_header(App* app, Canvas* c, const uint16_t* icon, const char* title) {
    canvas_set_color(c, fg(app));
    draw_icon(c, 3, 1, icon, 9, 9);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 16, 10, title);
    canvas_draw_line(c, 0, 12, 127, 12);
}

static void draw_row(App* app, Canvas* c, int row, bool sel, const char* label, const char* value, bool arrows) {
    Color f = fg(app), b = bg(app);
    int y = LIST_Y + row * LIST_ROW;
    canvas_set_font(c, FontSecondary);
    if(sel) {
        canvas_set_color(c, f);
        canvas_draw_rbox(c, 1, y, 121, LIST_ROW - 1, 2);
        canvas_set_color(c, b);
    } else {
        canvas_set_color(c, f);
    }
    canvas_draw_str_aligned(c, 5, y + 2, AlignLeft, AlignTop, label);
    if(value && value[0]) {
        if(arrows) {
            int vw = canvas_string_width(c, value);
            canvas_draw_str_aligned(c, 117, y + 2, AlignRight, AlignTop, ">");
            canvas_draw_str_aligned(c, 111, y + 2, AlignRight, AlignTop, value);
            canvas_draw_str_aligned(c, 111 - vw - 3, y + 2, AlignRight, AlignTop, "<");
        } else {
            canvas_draw_str_aligned(c, 117, y + 2, AlignRight, AlignTop, value);
        }
    }
}

static const char* on_off(uint8_t v) {
    return v ? "On" : "Off";
}

static void settings_draw(App* app, Canvas* c) {
    static const char* labels[] = {
        "Sound", "Volume", "Vibration", "LED", "Theme", "Intro animation", "Reset scores"};
    static const char* vols[] = {"Low", "Medium", "High"};
    SaveData* s = &app->save;
    Color f = fg(app), b = bg(app);
    clear_bg(app, c);
    draw_header(app, c, ICON_GEAR, "SETTINGS");
    for(int r = 0; r < LIST_VISIBLE; r++) {
        int i = app->set_top + r;
        if(i >= SetCount) break;
        bool sel = app->set_sel == i;
        const char* v = "";
        switch(i) {
        case SetSound:
            v = on_off(s->sound);
            break;
        case SetVolume:
            v = vols[s->volume % VolCount];
            break;
        case SetVibro:
            v = on_off(s->vibro);
            break;
        case SetLed:
            v = on_off(s->led);
            break;
        case SetTheme:
            v = s->dark ? "Dark" : "Light";
            break;
        case SetIntro:
            v = on_off(s->intro);
            break;
        default:
            v = sel ? "OK" : "...";
            break;
        }
        draw_row(app, c, r, sel, labels[i], v, sel && i != SetReset);
    }
    scrollbar(c, 124, LIST_Y, LIST_VISIBLE * LIST_ROW - 1, app->set_top, SetCount, LIST_VISIBLE, f);

    if(app->confirm) {
        render_fade(c, 0, 0, 128, 64, 8, b == ColorBlack);
        panel(c, 12, 9, 104, 46, f, b);
        canvas_set_color(c, f);
        canvas_set_font(c, FontPrimary);
        canvas_draw_str_aligned(c, 64, 19, AlignCenter, AlignBottom, "Reset scores?");
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(c, 64, 22, AlignCenter, AlignTop, "Top 10 and statistics");
        static const char* opts[] = {"No", "Yes"};
        for(int i = 0; i < 2; i++) {
            int x = 22 + i * 44;
            bool sel = app->confirm_sel == i;
            canvas_set_color(c, f);
            if(sel)
                canvas_draw_rbox(c, x, 37, 40, 13, 3);
            else
                canvas_draw_rframe(c, x, 37, 40, 13, 3);
            canvas_set_color(c, sel ? b : f);
            canvas_set_font(c, FontPrimary);
            canvas_draw_str_aligned(c, x + 20, 47, AlignCenter, AlignBottom, opts[i]);
        }
    }
}

static void settings_change(App* app, int dir) {
    SaveData* s = &app->save;
    switch(app->set_sel) {
    case SetSound:
        s->sound = !s->sound;
        fx_toggle(app, s->sound);
        break;
    case SetVolume:
        s->volume = (uint8_t)((s->volume + VolCount + dir) % VolCount);
        fx_test_volume(app);
        break;
    case SetVibro:
        s->vibro = !s->vibro;
        fx_toggle(app, s->vibro);
        fx_test_vibro(app);
        break;
    case SetLed:
        s->led = !s->led;
        fx_toggle(app, s->led);
        fx_test_led(app);
        break;
    case SetTheme:
        s->dark = !s->dark;
        app->game.dark = s->dark;
        fx_nav(app);
        break;
    case SetIntro:
        s->intro = !s->intro;
        fx_toggle(app, s->intro);
        break;
    default:
        break;
    }
}

static void settings_input(App* app, const InputEvent* ev) {
    if(ev->type != InputTypeShort && ev->type != InputTypeRepeat) return;
    if(app->confirm) {
        if(ev->type != InputTypeShort) return;
        if(ev->key == InputKeyLeft || ev->key == InputKeyRight) {
            app->confirm_sel ^= 1;
            fx_nav(app);
        } else if(ev->key == InputKeyOk) {
            if(app->confirm_sel == 1) {
                store_reset_scores(app);
                fx_select(app);
            } else {
                fx_back(app);
            }
            app->confirm = false;
        } else if(ev->key == InputKeyBack) {
            app->confirm = false;
            fx_back(app);
        }
        return;
    }
    switch(ev->key) {
    case InputKeyUp:
        app->set_sel = (app->set_sel + SetCount - 1) % SetCount;
        fx_nav(app);
        break;
    case InputKeyDown:
        app->set_sel = (app->set_sel + 1) % SetCount;
        fx_nav(app);
        break;
    case InputKeyLeft:
    case InputKeyRight:
        if(ev->type == InputTypeShort && app->set_sel != SetReset) {
            settings_change(app, ev->key == InputKeyRight ? 1 : -1);
        }
        break;
    case InputKeyOk:
        if(ev->type != InputTypeShort) break;
        if(app->set_sel == SetReset) {
            app->confirm = true;
            app->confirm_sel = 0;
            fx_select(app);
        } else {
            settings_change(app, 1);
        }
        break;
    case InputKeyBack:
        if(ev->type == InputTypeShort) {
            store_save(app);
            fx_back(app);
            screens_enter(app, ScrTitle, true);
        }
        break;
    default:
        break;
    }
    if(app->set_sel < app->set_top) app->set_top = app->set_sel;
    if(app->set_sel >= app->set_top + LIST_VISIBLE) app->set_top = app->set_sel - LIST_VISIBLE + 1;
}

/* ---------- Leaderboard ---------- */

#define STAT_COUNT 7

static void scores_draw(App* app, Canvas* c) {
    Color f = fg(app), b = bg(app);
    SaveData* s = &app->save;
    char buf[24], val[24];
    clear_bg(app, c);
    draw_header(app, c, ICON_TROPHY, app->scores_tab ? "STATS" : "TOP 10");

    /* tab switch hint: two dots at the top right */
    canvas_set_color(c, f);
    for(int i = 0; i < 2; i++) {
        if(i == app->scores_tab)
            canvas_draw_rbox(c, 112 + i * 7, 3, 5, 5, 1);
        else
            canvas_draw_rframe(c, 112 + i * 7, 3, 5, 5, 1);
    }
    canvas_set_font(c, FontSecondary);
    canvas_draw_str_aligned(c, 108, 9, AlignRight, AlignBottom, app->scores_tab ? "<" : ">");

    if(app->scores_tab == 0) {
        for(int r = 0; r < LIST_VISIBLE; r++) {
            int i = app->scores_top + r;
            if(i >= TOP_COUNT) break;
            const ScoreEntry* e = &s->top[i];
            int y = LIST_Y + r * LIST_ROW;
            bool hl = app->new_rank == i && e->score;
            if(hl) {
                canvas_set_color(c, f);
                canvas_draw_rbox(c, 1, y, 121, LIST_ROW - 1, 2);
                canvas_set_color(c, b);
            } else {
                canvas_set_color(c, f);
            }
            snprintf(buf, sizeof(buf), "%d.", i + 1);
            canvas_draw_str_aligned(c, 16, y + 2, AlignRight, AlignTop, buf);
            if(e->score) {
                snprintf(val, sizeof(val), "%05lu", (unsigned long)e->score);
                canvas_set_font(c, FontPrimary);
                canvas_draw_str_aligned(c, 22, y + 1, AlignLeft, AlignTop, val);
                canvas_set_font(c, FontSecondary);
                snprintf(
                    val,
                    sizeof(val),
                    "%02d.%02d. %02d:%02d",
                    e->day,
                    e->month,
                    e->hour,
                    e->minute);
                canvas_draw_str_aligned(c, 118, y + 2, AlignRight, AlignTop, val);
            } else {
                canvas_draw_str_aligned(c, 22, y + 2, AlignLeft, AlignTop, "-----");
            }
            if(!hl && r < LIST_VISIBLE - 1) {
                canvas_set_color(c, f);
                for(int x = 5; x < 118; x += 2) canvas_draw_dot(c, x, y + LIST_ROW - 1);
            }
        }
        scrollbar(c, 124, LIST_Y, LIST_VISIBLE * LIST_ROW - 1, app->scores_top, TOP_COUNT, LIST_VISIBLE, f);
    } else {
        static const char* labels[STAT_COUNT] = {
            "Best score", "Games played", "Total score", "Average score", "Jumps", "Ducks", "Time played"};
        for(int r = 0; r < LIST_VISIBLE; r++) {
            int i = app->scores_top + r;
            if(i >= STAT_COUNT) break;
            switch(i) {
            case 0:
                snprintf(val, sizeof(val), "%lu", (unsigned long)store_best(app));
                break;
            case 1:
                snprintf(val, sizeof(val), "%lu", (unsigned long)s->games);
                break;
            case 2:
                snprintf(val, sizeof(val), "%lu", (unsigned long)s->total_score);
                break;
            case 3:
                snprintf(val, sizeof(val), "%lu", (unsigned long)(s->games ? s->total_score / s->games : 0));
                break;
            case 4:
                snprintf(val, sizeof(val), "%lu", (unsigned long)s->jumps);
                break;
            case 5:
                snprintf(val, sizeof(val), "%lu", (unsigned long)s->ducks);
                break;
            default:
                snprintf(
                    val,
                    sizeof(val),
                    "%lu:%02lu h",
                    (unsigned long)(s->play_seconds / 3600),
                    (unsigned long)(s->play_seconds / 60 % 60));
                break;
            }
            draw_row(app, c, r, false, labels[i], val, false);
            if(r < LIST_VISIBLE - 1 && i < STAT_COUNT - 1) {
                int y = LIST_Y + r * LIST_ROW + LIST_ROW - 1;
                canvas_set_color(c, f);
                for(int x = 5; x < 118; x += 2) canvas_draw_dot(c, x, y);
            }
        }
        scrollbar(c, 124, LIST_Y, LIST_VISIBLE * LIST_ROW - 1, app->scores_top, STAT_COUNT, LIST_VISIBLE, f);
    }
}

static void scores_input(App* app, const InputEvent* ev) {
    if(ev->type != InputTypeShort && ev->type != InputTypeRepeat) return;
    int total = app->scores_tab ? STAT_COUNT : TOP_COUNT;
    if(ev->key == InputKeyUp && app->scores_top > 0) {
        app->scores_top--;
        fx_nav(app);
    } else if(ev->key == InputKeyDown && app->scores_top + LIST_VISIBLE < total) {
        app->scores_top++;
        fx_nav(app);
    } else if((ev->key == InputKeyLeft || ev->key == InputKeyRight) && ev->type == InputTypeShort) {
        uint8_t tab = ev->key == InputKeyRight ? 1 : 0;
        if(tab != app->scores_tab) {
            app->scores_tab = tab;
            app->scores_top = 0;
            fx_nav(app);
        }
    } else if((ev->key == InputKeyBack || ev->key == InputKeyOk) && ev->type == InputTypeShort) {
        fx_back(app);
        screens_enter(app, ScrTitle, true);
    }
}

/* ---------- Help ---------- */

#define HELP_PAGES 3

static void help_draw(App* app, Canvas* c) {
    static const char* titles[HELP_PAGES] = {"CONTROLS", "THE RUN", "ABOUT"};
    static const char* lines[HELP_PAGES][4] = {
        {"OK / Up: jump", "Hold it: jump higher", "Down: duck / drop", "Back: pause"},
        {"Jump the cacti,", "duck the birds.", "It keeps speeding", "up. Night at 700!"},
        {"Dino Runner v" APP_VERSION, "by King-Kong-341", "Original game:", "Chromium Authors"},
    };
    Color f = fg(app), b = bg(app);
    uint8_t p = app->help_page;
    uint32_t t = app->screen_t;

    /* a little animated scene on the right */
    fb_clear(app->fb, false);
    int gy = 44;
    for(int x = 84; x < 128; x++) fb_px(app->fb, x, gy, true);
    if(p == 0) {
        /* the dino jumping over and over */
        float ph = (float)(t % 1400) / 1400.0f;
        int jy = ph < 0.5f ? (int)(sinf(ph * 2 * 3.14159265f) * 14.0f) : 0;
        if(jy < 0) jy = 0;
        const DinoSprite* s = jy > 0 ? &SPR_TREX_STAND : ((t / 83) % 2 ? &SPR_TREX_RUN2 : &SPR_TREX_RUN1);
        fb_sprite(app->fb, s, 96, gy - 20 - jy, 128, 16);
    } else if(p == 1) {
        fb_sprite(app->fb, (t / 167) % 2 ? &SPR_PTERO2 : &SPR_PTERO1, 99, 1, 128, 16);
        fb_sprite(app->fb, &SPR_CACTUS_SMALL1, 90, gy - 15, 128, 16);
        fb_sprite(app->fb, &SPR_CACTUS_LARGE1, 110, gy - 22, 128, 16);
    } else {
        bool blink = (t % 2600) > 2350;
        fb_sprite(app->fb, blink ? &SPR_TREX_BLINK : &SPR_TREX_STAND, 104, gy - 20, 128, 16);
        fb_sprite(app->fb, &SPR_CLOUD, 98, 6, 128, 16);
    }
    if(dark(app)) fb_invert(app->fb, 16);
    render_blit(c, app->fb);

    canvas_set_color(c, f);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str(c, 3, 10, titles[p]);
    canvas_draw_line(c, 3, 12, 3 + canvas_string_width(c, titles[p]), 12);
    canvas_set_font(c, FontSecondary);
    for(int i = 0; i < 4; i++) canvas_draw_str(c, 3, 22 + i * 9, lines[p][i]);

    canvas_set_color(c, b);
    canvas_draw_box(c, 0, 54, 128, 10);
    canvas_set_color(c, f);
    int x0 = 64 - (HELP_PAGES * 7 - 3) / 2;
    for(int i = 0; i < HELP_PAGES; i++) {
        if(i == p)
            canvas_draw_rbox(c, x0 + i * 7, 57, 4, 4, 1);
        else
            canvas_draw_rframe(c, x0 + i * 7, 57, 4, 4, 1);
    }
    if(p > 0) canvas_draw_str(c, 2, 62, "<");
    if(p < HELP_PAGES - 1) canvas_draw_str_aligned(c, 125, 62, AlignRight, AlignBottom, ">");
}

static void help_input(App* app, const InputEvent* ev) {
    if(ev->type != InputTypeShort) return;
    if(ev->key == InputKeyRight || ev->key == InputKeyOk) {
        if(app->help_page + 1 < HELP_PAGES) {
            app->help_page++;
            app->screen_t = 0;
            fx_nav(app);
        } else if(ev->key == InputKeyOk) {
            fx_back(app);
            screens_enter(app, ScrTitle, true);
        }
    } else if(ev->key == InputKeyLeft && app->help_page > 0) {
        app->help_page--;
        app->screen_t = 0;
        fx_nav(app);
    } else if(ev->key == InputKeyBack) {
        fx_back(app);
        screens_enter(app, ScrTitle, true);
    }
}

/* ---------- Dispatch ---------- */

void screens_start(App* app) {
    fresh_game(app);
    app->new_rank = -1;
    if(app->save.intro) {
        app->boot_fired = 0;
        screens_enter(app, ScrBoot, false);
    } else {
        screens_enter(app, ScrTitle, true);
    }
}

void screens_enter(App* app, ScreenId s, bool fade) {
    app->screen = s;
    app->screen_t = 0;
    app->fading = fade;
    app->fade_t = 0;
    app->dirty = true;
}

bool screens_wants_steps(App* app) {
    return (app->screen == ScrTitle || app->screen == ScrGame) && !app->paused;
}

/* one 60 Hz game frame */
void screens_step(App* app) {
    if(!screens_wants_steps(app)) return;
    Game* g = &app->game;
    game_step(g);
    if(app->screen == ScrGame) {
        handle_events(app);
    } else {
        g->events = 0;
    }
}

void screens_update(App* app, uint32_t dt) {
    app->screen_t += dt;
    if(app->fading) {
        app->fade_t += dt;
        if(app->fade_t >= FADE_MS) app->fading = false;
    }
    if(app->title_fade > 0) {
        app->title_fade -= (float)dt / TITLE_FADE_MS;
        if(app->title_fade < 0) app->title_fade = 0;
    }
    if(app->screen == ScrBoot) boot_update(app);
    if(app->screen == ScrGame && app->game.crashed && app->new_rank == 0 && app->game_over_handled &&
       app->game.clock - app->game.crash_clock > 450.0f) {
        app->game_over_handled = false;
        fx_new_best(app);
    }
}

void screens_draw(App* app, Canvas* c) {
    canvas_set_bitmap_mode(c, false);
    switch(app->screen) {
    case ScrBoot:
        boot_draw(app, c);
        break;
    case ScrTitle:
        title_draw(app, c);
        break;
    case ScrGame:
        game_draw(app, c);
        break;
    case ScrSettings:
        settings_draw(app, c);
        break;
    case ScrScores:
        scores_draw(app, c);
        break;
    case ScrHelp:
        help_draw(app, c);
        break;
    }
    if(app->fading) {
        float k = 1.0f - (float)app->fade_t / FADE_MS;
        render_fade(c, 0, 0, 128, 64, (uint8_t)(k * 16.0f + 0.5f), bg(app) == ColorBlack);
    }
}

void screens_input(App* app, const InputEvent* ev) {
    app->dirty = true;
    switch(app->screen) {
    case ScrBoot:
        if(ev->type == InputTypeShort) {
            if(ev->key == InputKeyBack) {
                app->running = false;
            } else {
                screens_enter(app, ScrTitle, true);
            }
        }
        break;
    case ScrTitle:
        title_input(app, ev);
        break;
    case ScrGame:
        game_input(app, ev);
        break;
    case ScrSettings:
        settings_input(app, ev);
        break;
    case ScrScores:
        scores_input(app, ev);
        break;
    case ScrHelp:
        help_input(app, ev);
        break;
    }
}
