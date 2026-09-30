/*
 * Framebuffer rendering.
 *
 * The game is drawn into our own 128x64 1-bit framebuffer (XBM layout,
 * bit set = black) in the same order as the original canvas: ground,
 * moon/stars, clouds, obstacles, score, T-Rex, game-over panel. The canvas
 * "container" clip of the intro and the night-mode colour inversion (a CSS
 * filter in Chrome, faded in over 1.5 s) are applied to the finished frame,
 * so everything inverts together - just like the whole page does in Chrome.
 */
#include "dino.h"

static const uint8_t BAYER[4][4] = {
    {0, 8, 2, 10},
    {12, 4, 14, 6},
    {3, 11, 1, 9},
    {15, 7, 13, 5},
};

void fb_px(uint8_t* fb, int x, int y, bool black) {
    if((unsigned)x >= 128 || (unsigned)y >= 64) return;
    uint8_t* b = &fb[y * 16 + (x >> 3)];
    uint8_t m = (uint8_t)(1 << (x & 7));
    if(black)
        *b |= m;
    else
        *b &= (uint8_t)~m;
}

void fb_clear(uint8_t* fb, bool black) {
    memset(fb, black ? 0xFF : 0x00, 128 * 64 / 8);
}

void fb_box(uint8_t* fb, int x, int y, int w, int h, bool black) {
    for(int j = y; j < y + h; j++) {
        for(int i = x; i < x + w; i++) fb_px(fb, i, j, black);
    }
}

/* opacity: 16 = solid, lower values dither the ink (fading moon/stars) */
void fb_sprite(uint8_t* fb, const DinoSprite* s, int sx, int sy, int clip_x, uint8_t opacity) {
    const int bpr = (s->w + 7) / 8;
    for(int j = 0; j < s->h; j++) {
        int y = sy + j;
        if((unsigned)y >= 64) continue;
        for(int i = 0; i < s->w; i++) {
            int x = sx + i;
            if(x < 0 || x >= clip_x || x >= 128) continue;
            int byte = j * bpr + (i >> 3);
            uint8_t bit = (uint8_t)(1 << (i & 7));
            if(s->ink[byte] & bit) {
                if(opacity >= 16 || BAYER[y & 3][x & 3] < opacity) fb_px(fb, x, y, true);
            } else if(s->mask && (s->mask[byte] & bit) && opacity >= 16) {
                fb_px(fb, x, y, false);
            }
        }
    }
}

static int half_floor(float v) {
    return (int)floorf(v / 2.0f);
}

void fb_world_sprite(uint8_t* fb, const DinoSprite* s, float wx, float wy, int clip_x, uint8_t opacity) {
    int sx = half_floor(wx + (float)s->ox);
    int sy = half_floor(wy + (float)s->oy - (float)VIEW_CROP);
    fb_sprite(fb, s, sx, sy, clip_x, opacity);
}

static const uint8_t* glyph(char c) {
    for(int i = 0; FONT_CHARS[i]; i++) {
        if(FONT_CHARS[i] == c) return FONT_ROWS[i];
    }
    return NULL;
}

/* width of a glyph in pixels (for proportional text) */
static int glyph_width(const uint8_t* g) {
    int w = 0;
    for(int r = 0; r < 7; r++) {
        for(int c = 0; c < 5; c++) {
            if((g[r] & (0x10 >> c)) && c + 1 > w) w = c + 1;
        }
    }
    return w ? w : 3;
}

/* pitch > 0: fixed advance, pitch == 0: proportional (glyph width + 1) */
static int advance(const char* s, int pitch) {
    if(pitch > 0) return pitch;
    const uint8_t* g = glyph(*s);
    return (g ? glyph_width(g) : 3) + 1;
}

int fb_text_width(const char* s, int pitch, int scale) {
    int w = 0;
    for(const char* p = s; *p; p++) w += advance(p, pitch);
    return w ? (w - 1 - (pitch > 0 ? pitch - 6 : 0)) * scale : 0;
}

int fb_text(uint8_t* fb, int x, int y, const char* s, int pitch, int scale, bool black) {
    for(; *s; x += advance(s, pitch) * scale, s++) {
        const uint8_t* g = glyph(*s);
        if(!g) continue;
        for(int r = 0; r < 7; r++) {
            for(int c = 0; c < 5; c++) {
                if(!(g[r] & (0x10 >> c))) continue;
                for(int dy = 0; dy < scale; dy++) {
                    for(int dx = 0; dx < scale; dx++) {
                        fb_px(fb, x + c * scale + dx, y + r * scale + dy, black);
                    }
                }
            }
        }
    }
    return x;
}

void fb_invert(uint8_t* fb, uint8_t level) {
    if(level == 0) return;
    if(level >= 16) {
        for(int i = 0; i < 128 * 64 / 8; i++) fb[i] ^= 0xFF;
        return;
    }
    for(int y = 0; y < 64; y++) {
        for(int x = 0; x < 128; x++) {
            if(BAYER[y & 3][x & 3] < level) fb[y * 16 + (x >> 3)] ^= (uint8_t)(1 << (x & 7));
        }
    }
}

/* ---------- The game scene ---------- */

static void draw_number(uint8_t* fb, int x, int y, uint32_t value, int units) {
    char buf[8];
    if(units > 6) units = 6;
    for(int i = units - 1; i >= 0; i--) {
        buf[i] = (char)('0' + value % 10);
        value /= 10;
    }
    buf[units] = 0;
    fb_text(fb, x, y, buf, 6, 1, true);
}

void render_game(uint8_t* fb, const Game* g, uint32_t high_score, bool show_hud, bool game_over_panel) {
    static const DinoSprite* const MOON[NIGHT_PHASES] = {
        &SPR_MOON0, &SPR_MOON1, &SPR_MOON2, &SPR_MOON3, &SPR_MOON4, &SPR_MOON5, &SPR_MOON6};
    const int clip = (int)(game_clip_width(g) / 2.0f + 0.5f);

    fb_clear(fb, false);

    /* horizon line */
    for(int k = 0; k < 2; k++) {
        fb_world_sprite(
            fb, g->line_src[k] ? &SPR_HORIZON1 : &SPR_HORIZON0, g->line_x[k], HORIZON_Y, clip, 16);
    }

    /* night sky (drawn black here, the inversion turns it white) */
    if(g->night_opacity > 0) {
        uint8_t op = (uint8_t)(g->night_opacity * 16.0f + 0.5f);
        if(op > 16) op = 16;
        if(g->draw_stars) {
            fb_world_sprite(fb, &SPR_STAR1, floorf(g->star_x[0] + 0.5f), g->star_y[0], clip, op);
            fb_world_sprite(fb, &SPR_STAR2, floorf(g->star_x[1] + 0.5f), g->star_y[1], clip, op);
        }
        fb_world_sprite(fb, MOON[g->moon_phase], floorf(g->moon_x + 0.5f), NIGHT_MOON_Y, clip, op);
    }

    for(uint8_t i = 0; i < g->nclouds; i++) {
        fb_world_sprite(fb, &SPR_CLOUD, g->clouds[i].x, g->clouds[i].y, clip, 16);
    }

    for(uint8_t i = 0; i < g->nobs; i++) {
        const Obstacle* o = &g->obs[i];
        if(o->remove) continue;
        fb_world_sprite(fb, game_obstacle_sprite(o), o->x, o->y, clip, 16);
    }

    /* distance meter: score top right, "HI" high score to its left */
    if(show_hud) {
        int units = g->max_units;
        int x = 128 - units * 6;
        if(g->paint) draw_number(fb, x, 1, g->shown, units);
        if(high_score > 0) {
            int hx = x - 6 * (units + 4); /* "HI 00000" + one space */
            fb_text(fb, hx, 1, "HI", 6, 1, true);
            draw_number(fb, hx + 18, 1, high_score, units);
        }
    }

    fb_world_sprite(fb, game_trex_sprite(g), g->trex.x, g->trex.y, clip, 16);

    if(game_over_panel) {
        /* "G A M E  O V E R" centred, restart button below (game_over_panel.ts) */
        const char* text = "G A M E  O V E R";
        int tw = fb_text_width(text, 6, 1);
        int ty = (int)floorf(((WORLD_H - 25) / 3.0f + 0.5f - VIEW_CROP) / 2.0f);
        fb_text(fb, 64 - tw / 2, ty, text, 6, 1, true);
        fb_world_sprite(fb, &SPR_RESTART, WORLD_W / 2 - 16, WORLD_H / 2, 128, 16);
    }

    /* the canvas container is only as wide as the T-Rex before the intro */
    if(clip < 128) fb_box(fb, clip, 0, 128 - clip, 64, false);

    fb_invert(fb, (uint8_t)(game_invert_level(g) * 16.0f + 0.5f));
}

/* ---------- Canvas output ---------- */

void render_blit(Canvas* canvas, const uint8_t* fb) {
    canvas_set_color(canvas, ColorBlack);
    canvas_set_bitmap_mode(canvas, true);
    canvas_draw_xbm(canvas, 0, 0, 128, 64, fb);
    canvas_set_bitmap_mode(canvas, false);
}

void render_fade(Canvas* canvas, int x, int y, int w, int h, uint8_t lvl, bool black) {
    if(lvl == 0 || w <= 0 || h <= 0) return;
    if(w > 128) w = 128;
    uint8_t mask[16 * 4];
    int bpr = (w + 7) / 8;
    memset(mask, 0, sizeof(mask));
    for(int r = 0; r < 4; r++) {
        for(int i = 0; i < w; i++) {
            if(BAYER[(y + r) & 3][(x + i) & 3] < lvl) mask[r * bpr + (i >> 3)] |= (uint8_t)(1 << (i & 7));
        }
    }
    canvas_set_color(canvas, black ? ColorBlack : ColorWhite);
    canvas_set_bitmap_mode(canvas, true);
    for(int yy = 0; yy < h; yy += 4) {
        int hb = h - yy < 4 ? h - yy : 4;
        canvas_draw_xbm(canvas, x, y + yy, w, hb, mask);
    }
    canvas_set_bitmap_mode(canvas, false);
    canvas_set_color(canvas, ColorBlack);
}
