/*
 * The Chrome dino game, ported line by line from the Chromium source
 * (offline.ts, trex.ts, obstacle.ts, horizon.ts, horizon_line.ts, cloud.ts,
 * night_mode.ts, distance_meter.ts).
 *
 * game_step() is one requestAnimationFrame update at 60 fps (16.67 ms), so
 * every per-frame rule of the original (speed += acceleration, integer
 * floor() movement, Math.round() in the jump) behaves exactly the same.
 * JavaScript's Math.round() rounds .5 towards +infinity - js_round() does
 * the same, C's roundf() would not.
 */
#include "dino.h"

/* ---------- JavaScript helpers ---------- */

static float js_random(Game* g) {
    uint32_t x = g->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g->rng = x;
    return (float)(x >> 8) / 16777216.0f;
}

/* utils.ts getRandomNum() */
static int random_num(Game* g, int min, int max) {
    return (int)floorf(js_random(g) * (float)(max - min + 1)) + min;
}

static float js_round(float v) {
    return floorf(v + 0.5f);
}

/* ---------- Obstacle types (offline_sprite_definitions.ts) ---------- */

typedef struct {
    int16_t w, h;
    int16_t ypos[3];
    uint8_t nypos;
    float multiple_speed;
    int16_t min_gap;
    float min_speed;
    float speed_offset;
    CBox boxes[5];
    uint8_t nboxes;
    uint8_t frames;
    float frame_rate;
} ObsDef;

static const ObsDef OBS[ObsTypeCount] = {
    [ObsCactusSmall] =
        {17, 35, {105}, 1, 4, 120, 0, 0, {{0, 7, 5, 27}, {4, 0, 6, 34}, {10, 4, 7, 14}}, 3, 0, 0},
    [ObsCactusLarge] =
        {25, 50, {90}, 1, 7, 120, 0, 0, {{0, 12, 7, 38}, {8, 0, 7, 49}, {13, 10, 10, 38}}, 3, 0, 0},
    [ObsPterodactyl] =
        {46,
         40,
         {100, 75, 50},
         3,
         999,
         150,
         8.5f,
         0.8f,
         {{15, 15, 16, 5}, {18, 21, 24, 6}, {2, 14, 4, 3}, {6, 10, 4, 7}, {10, 8, 6, 9}},
         5,
         2,
         1000.0f / 6.0f},
};

/* trex.ts collision boxes */
static const CBox TREX_RUN_BOXES[] =
    {{22, 0, 17, 16}, {1, 18, 30, 9}, {10, 35, 14, 8}, {1, 24, 29, 5}, {5, 30, 21, 4}, {9, 34, 15, 4}};
static const CBox TREX_DUCK_BOXES[] = {{1, 18, 55, 25}};

typedef struct {
    uint8_t frames;
    float ms;
} AnimInfo;

static const AnimInfo ANIM[] = {
    [TrexCrashed] = {1, 1000.0f / 60.0f},
    [TrexDucking] = {2, 1000.0f / 8.0f},
    [TrexJumping] = {1, 1000.0f / 60.0f},
    [TrexRunning] = {2, 1000.0f / 12.0f},
    [TrexWaiting] = {2, 1000.0f / 3.0f},
};

/* ---------- T-Rex (trex.ts) ---------- */

static void trex_update(Game* g, float dt, int status);

static void trex_set_blink_delay(Game* g) {
    g->trex.blink_delay = ceilf(js_random(g) * (float)TREX_BLINK_TIMING);
}

static void trex_blink(Game* g) {
    Trex* t = &g->trex;
    if(g->clock - t->anim_start >= t->blink_delay) {
        /* waiting frames are [blink, stand] */
        t->shows_blink = t->frame == 0;
        if(t->frame == 1) {
            trex_set_blink_delay(g);
            t->anim_start = g->clock;
            t->blink_count++;
        }
    }
}

static void trex_set_duck(Game* g, bool ducking) {
    Trex* t = &g->trex;
    if(ducking && t->status != TrexDucking) {
        trex_update(g, 0, TrexDucking);
        t->ducking = true;
    } else if(t->status == TrexDucking) {
        trex_update(g, 0, TrexRunning);
        t->ducking = false;
    }
}

static void trex_update(Game* g, float dt, int status) {
    Trex* t = &g->trex;
    t->timer += dt;
    if(status >= 0) {
        t->status = (TrexStatus)status;
        t->frame = 0;
        t->ms_per_frame = ANIM[status].ms;
        if(status == TrexWaiting) {
            t->anim_start = g->clock;
            trex_set_blink_delay(g);
        }
    }
    if(t->playing_intro && t->x < TREX_START_X) {
        t->x += js_round(((float)TREX_START_X / TREX_INTRO_DURATION) * dt);
        t->x_initial = t->x;
    }
    if(t->status == TrexWaiting) trex_blink(g);
    if(t->timer >= t->ms_per_frame) {
        t->frame = (t->frame == ANIM[t->status].frames - 1) ? 0 : t->frame + 1;
        t->timer = 0;
    }
    if(t->speed_drop && t->y == TREX_GROUND_Y) {
        t->speed_drop = false;
        trex_set_duck(g, true);
    }
}

static void trex_reset(Game* g) {
    Trex* t = &g->trex;
    t->x = t->x_initial;
    t->y = TREX_GROUND_Y;
    t->jump_velocity = 0;
    t->jumping = false;
    t->ducking = false;
    trex_update(g, 0, TrexRunning);
    t->speed_drop = false;
    t->jump_count = 0;
}

static void trex_start_jump(Game* g, float speed) {
    Trex* t = &g->trex;
    if(!t->jumping) {
        trex_update(g, 0, TrexJumping);
        t->jump_velocity = TREX_INITIAL_JUMP_VELOCITY - (speed / 10.0f);
        t->jumping = true;
        t->reached_min_height = false;
        t->speed_drop = false;
    }
}

static void trex_end_jump(Game* g) {
    Trex* t = &g->trex;
    if(t->reached_min_height && t->jump_velocity < TREX_DROP_VELOCITY) {
        t->jump_velocity = TREX_DROP_VELOCITY;
    }
}

static void trex_update_jump(Game* g, float dt) {
    Trex* t = &g->trex;
    const float frames_elapsed = dt / ANIM[t->status].ms;
    if(t->speed_drop) {
        t->y += js_round(t->jump_velocity * TREX_SPEED_DROP_COEF * frames_elapsed);
    } else {
        t->y += js_round(t->jump_velocity * frames_elapsed);
    }
    t->jump_velocity += TREX_GRAVITY * frames_elapsed;
    if(t->y < TREX_GROUND_Y - TREX_MIN_JUMP_HEIGHT || t->speed_drop) {
        t->reached_min_height = true;
    }
    if(t->y < TREX_MAX_JUMP_HEIGHT || t->speed_drop) trex_end_jump(g);
    if(t->y > TREX_GROUND_Y) {
        trex_reset(g);
        t->jump_count++;
    }
}

static void trex_set_speed_drop(Game* g) {
    g->trex.speed_drop = true;
    g->trex.jump_velocity = 1;
}

/* ---------- Obstacles (obstacle.ts) ---------- */

static void obstacle_init(Game* g, Obstacle* o, ObsType type, float speed) {
    const ObsDef* d = &OBS[type];
    memset(o, 0, sizeof(Obstacle));
    o->type = type;
    o->size = (uint8_t)random_num(g, 1, CFG_MAX_OBSTACLE_LENGTH);
    o->x = (float)(WORLD_W + d->w); /* xOffset = obstacleType.width */
    memcpy(o->boxes, d->boxes, sizeof(CBox) * d->nboxes);
    o->nboxes = d->nboxes;
    if(o->size > 1 && d->multiple_speed > speed) o->size = 1;
    o->width = (int16_t)(d->w * o->size);
    o->y = d->nypos > 1 ? d->ypos[random_num(g, 0, d->nypos - 1)] : d->ypos[0];
    if(o->size > 1) {
        o->boxes[1].w = (int16_t)(o->width - o->boxes[0].w - o->boxes[2].w);
        o->boxes[2].x = (int16_t)(o->width - o->boxes[2].w);
    }
    if(d->speed_offset != 0.0f) {
        o->speed_offset = js_random(g) > 0.5f ? d->speed_offset : -d->speed_offset;
    }
    /* getGap() */
    int min_gap = (int)js_round((float)o->width * speed + (float)d->min_gap * CFG_GAP_COEF);
    int max_gap = (int)js_round((float)min_gap * CFG_MAX_GAP_COEF);
    o->gap = random_num(g, min_gap, max_gap);
}

static void obstacle_update(Obstacle* o, float dt, float speed) {
    const ObsDef* d = &OBS[o->type];
    if(o->remove) return;
    if(d->speed_offset != 0.0f) speed += o->speed_offset;
    o->x -= floorf(speed * (dt / MS_PER_FRAME));
    if(d->frames) {
        o->timer += dt;
        if(o->timer >= d->frame_rate) {
            o->frame = o->frame == d->frames - 1 ? 0 : o->frame + 1;
            o->timer = 0;
        }
    }
    if(!(o->x + (float)o->width > 0.0f)) o->remove = true;
}

/* ---------- Horizon (horizon.ts) ---------- */

static bool duplicate_obstacle_check(Game* g, uint8_t next) {
    int count = 0;
    for(uint8_t i = 0; i < g->nhistory; i++) {
        count = g->history[i] == next ? count + 1 : 0;
    }
    return count >= CFG_MAX_OBSTACLE_DUP;
}

static void add_new_obstacle(Game* g, float speed) {
    /* The original simply re-rolls (recursively) until a type fits. */
    for(int guard = 0; guard < 64; guard++) {
        uint8_t idx = (uint8_t)random_num(g, 0, ObsTypeCount - 1);
        if(duplicate_obstacle_check(g, idx) || speed < OBS[idx].min_speed) continue;
        if(g->nobs < MAX_OBSTACLES) obstacle_init(g, &g->obs[g->nobs++], (ObsType)idx, speed);
        /* obstacleHistory.unshift(); splice(maxObstacleDuplication) */
        for(int i = CFG_MAX_OBSTACLE_DUP - 1; i > 0; i--) g->history[i] = g->history[i - 1];
        g->history[0] = idx;
        if(g->nhistory < CFG_MAX_OBSTACLE_DUP) g->nhistory++;
        return;
    }
}

static void update_obstacles(Game* g, float dt, float speed) {
    uint8_t removed = 0;
    for(uint8_t i = 0; i < g->nobs; i++) {
        obstacle_update(&g->obs[i], dt, speed);
        if(g->obs[i].remove) removed++;
    }
    if(removed) {
        /* updatedObstacles.shift() once per removed obstacle */
        memmove(g->obs, g->obs + removed, sizeof(Obstacle) * (g->nobs - removed));
        g->nobs -= removed;
    }
    if(g->nobs > 0) {
        Obstacle* last = &g->obs[g->nobs - 1];
        if(!last->following_created && last->x + (float)last->width > 0.0f &&
           last->x + (float)last->width + (float)last->gap < (float)WORLD_W) {
            last->following_created = true;
            add_new_obstacle(g, speed);
        }
    } else {
        add_new_obstacle(g, speed);
    }
}

static void add_cloud(Game* g) {
    if(g->nclouds >= CFG_MAX_CLOUDS) return;
    Cloud* c = &g->clouds[g->nclouds++];
    c->x = (float)WORLD_W;
    c->remove = false;
    c->gap = (int16_t)random_num(g, CLOUD_MIN_GAP, CLOUD_MAX_GAP);
    c->y = (int16_t)random_num(g, CLOUD_MAX_SKY_LEVEL, CLOUD_MIN_SKY_LEVEL);
}

static void update_clouds(Game* g, float dt, float speed) {
    float el_speed = CFG_BG_CLOUD_SPEED / 1000.0f * dt * speed;
    uint8_t n = g->nclouds;
    if(!n) {
        add_cloud(g);
        return;
    }
    for(int i = n - 1; i >= 0; i--) {
        Cloud* c = &g->clouds[i];
        if(c->remove) continue;
        c->x -= ceilf(el_speed);
        if(!(c->x + CLOUD_WIDTH > 0)) c->remove = true;
    }
    Cloud* last = &g->clouds[n - 1];
    if(n < CFG_MAX_CLOUDS && ((float)WORLD_W - last->x) > (float)last->gap &&
       CFG_CLOUD_FREQUENCY > js_random(g)) {
        add_cloud(g);
    }
    uint8_t k = 0;
    for(uint8_t i = 0; i < g->nclouds; i++) {
        if(!g->clouds[i].remove) g->clouds[k++] = g->clouds[i];
    }
    g->nclouds = k;
}

static void update_horizon_line(Game* g, float dt, float speed) {
    float increment = floorf(speed * (dt / MS_PER_FRAME));
    int pos = g->line_x[0] <= 0 ? 0 : 1;
    int other = 1 - pos;
    g->line_x[pos] -= increment;
    g->line_x[other] = g->line_x[pos] + HORIZON_SEG_W;
    if(g->line_x[pos] <= -HORIZON_SEG_W) {
        g->line_x[pos] += HORIZON_SEG_W * 2;
        g->line_x[other] = g->line_x[pos] - HORIZON_SEG_W;
        g->line_src[pos] = js_random(g) > HORIZON_BUMP_THRESHOLD ? 1 : 0;
    }
}

/* ---------- Night mode (night_mode.ts) ---------- */

static void place_stars(Game* g) {
    int segment = (int)js_round((float)NIGHT_CONTAINER / 2.0f);
    for(int i = 0; i < 2; i++) {
        g->star_x[i] = (float)random_num(g, segment * i, segment * (i + 1));
        g->star_y[i] = (int16_t)random_num(g, 0, NIGHT_STAR_MAX_Y);
    }
}

static float night_update_x(float pos, float speed) {
    return pos < -NIGHT_WIDTH ? (float)NIGHT_CONTAINER : pos - speed;
}

static void update_night(Game* g, bool activated) {
    if(activated && g->night_opacity == 0) {
        g->moon_phase++;
        if(g->moon_phase >= NIGHT_PHASES) g->moon_phase = 0;
    }
    if(activated && (g->night_opacity < 1 || g->night_opacity == 0)) {
        g->night_opacity += NIGHT_FADE_SPEED;
    } else if(g->night_opacity > 0) {
        g->night_opacity -= NIGHT_FADE_SPEED;
    }
    if(g->night_opacity > 0) {
        g->moon_x = night_update_x(g->moon_x, NIGHT_MOON_SPEED);
        if(g->draw_stars) {
            for(int i = 0; i < 2; i++) g->star_x[i] = night_update_x(g->star_x[i], NIGHT_STAR_SPEED);
        }
    } else {
        g->night_opacity = 0;
        place_stars(g);
    }
    g->draw_stars = true;
}

static void update_horizon(Game* g, float dt, float speed, bool obstacles, bool night) {
    update_horizon_line(g, dt, speed);
    update_night(g, night);
    update_clouds(g, dt, speed);
    if(obstacles) update_obstacles(g, dt, speed);
}

/* ---------- Distance meter (distance_meter.ts) ---------- */

static uint32_t actual_distance(float distance) {
    return distance > 0 ? (uint32_t)js_round(distance * METER_COEFFICIENT) : 0;
}

static bool meter_update(Game* g, float dt, float distance) {
    bool paint = true;
    bool play_sound = false;
    if(!g->achievement) {
        uint32_t d = actual_distance(distance);
        if(d > g->max_score && g->max_units == METER_MAX_UNITS) {
            g->max_units++;
            g->max_score = g->max_score * 10 + 9;
        }
        if(d > 0) {
            if(d % METER_ACHIEVEMENT == 0) {
                g->achievement = true;
                g->flash_timer = 0;
                play_sound = true;
            }
            g->shown = d;
        } else {
            g->shown = 0;
        }
    } else {
        if(g->flash_iterations <= METER_FLASH_ITERATIONS) {
            g->flash_timer += dt;
            if(g->flash_timer < METER_FLASH_DURATION) {
                paint = false;
            } else if(g->flash_timer > METER_FLASH_DURATION * 2) {
                g->flash_timer = 0;
                g->flash_iterations++;
            }
        } else {
            g->achievement = false;
            g->flash_iterations = 0;
            g->flash_timer = 0;
        }
    }
    g->paint = paint;
    return play_sound;
}

/* ---------- Runner (offline.ts) ---------- */

static void set_speed(Game* g, float new_speed) {
    float speed = new_speed > 0 ? new_speed : g->speed;
    if(WORLD_W < DEFAULT_WIDTH) {
        float mobile = speed * (float)WORLD_W / (float)DEFAULT_WIDTH * CFG_MOBILE_SPEED_COEF;
        g->speed = mobile > speed ? speed : mobile;
    } else if(new_speed > 0) {
        g->speed = new_speed;
    }
}

static void set_inverted(Game* g, bool inverted) {
    if(g->inverted != inverted) {
        g->inverted = inverted;
        g->invert_changed = g->clock;
    }
}

void game_init(Game* g, bool dark, uint32_t seed) {
    memset(g, 0, sizeof(Game));
    g->rng = seed ? seed : 0x2545F491u;
    g->dark = dark;
    g->invert_changed = -100000.0f;

    /* Horizon: one cloud, two ground segments, night mode */
    g->line_x[0] = 0;
    g->line_x[1] = HORIZON_SEG_W;
    g->line_src[0] = 0;
    g->line_src[1] = 1;
    add_cloud(g);
    place_stars(g);

    /* Distance meter */
    g->max_units = METER_MAX_UNITS;
    g->max_score = 99999;
    g->paint = true;

    /* T-Rex: waits at the left edge */
    Trex* t = &g->trex;
    t->y = TREX_GROUND_Y;
    trex_update(g, 0, TrexWaiting);

    g->speed = CFG_SPEED;
    set_speed(g, 0);
}

static void play_intro(Game* g) {
    if(!g->activated && !g->crashed) {
        g->playing_intro = true;
        g->trex.playing_intro = true;
        g->intro_t = 0;
        g->playing = true;
        g->activated = true;
    }
}

static void start_game(Game* g) {
    g->running_time = 0;
    g->playing_intro = false;
    g->trex.playing_intro = false;
}

static bool box_compare(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh) {
    return ax < bx + bw && ax + aw > bx && ay < by + bh && ah + ay > by;
}

static bool check_collision(Game* g, const Obstacle* o) {
    const Trex* t = &g->trex;
    const ObsDef* d = &OBS[o->type];
    float tx = t->x + 1, ty = t->y + 1, tw = TREX_WIDTH - 2, th = TREX_HEIGHT - 2;
    float ox = o->x + 1, oy = (float)o->y + 1, ow = (float)(d->w * o->size - 2), oh = (float)(d->h - 2);
    if(!box_compare(tx, ty, tw, th, ox, oy, ow, oh)) return false;
    const CBox* tb = t->ducking ? TREX_DUCK_BOXES : TREX_RUN_BOXES;
    int tn = t->ducking ? 1 : 6;
    for(int i = 0; i < tn; i++) {
        for(int k = 0; k < o->nboxes; k++) {
            const CBox* a = &tb[i];
            const CBox* b = &o->boxes[k];
            if(box_compare(
                   a->x + tx, a->y + ty, a->w, a->h, b->x + ox, b->y + oy, b->w, b->h)) {
                return true;
            }
        }
    }
    return false;
}

static void game_over(Game* g) {
    g->events |= EV_HIT;
    g->playing = false;
    g->crashed = true;
    g->achievement = false;
    g->crash_clock = g->clock;
    trex_update(g, 100, TrexCrashed);
    /* trex.draw(): a ducking dino is nudged one pixel when it crashes */
    if(g->trex.ducking) g->trex.x += 1;
}

void game_step(Game* g) {
    const float frame = MS_PER_FRAME;
    float dt = frame;
    Trex* t = &g->trex;
    g->clock += frame;

    if(g->playing) {
        if(t->jumping) trex_update_jump(g, dt);
        g->running_time += dt;
        bool has_obstacles = g->running_time > CFG_CLEAR_TIME;
        if(t->jump_count == 1 && !g->playing_intro) play_intro(g);

        if(g->playing_intro) {
            update_horizon(g, 0, g->speed, has_obstacles, false);
        } else if(!g->crashed) {
            bool night = g->dark != g->inverted;
            dt = !g->activated ? 0 : dt;
            update_horizon(g, dt, g->speed, has_obstacles, night);
        }

        bool collision = has_obstacles && g->nobs > 0 && check_collision(g, &g->obs[0]);
        if(!collision) {
            g->distance += g->speed * dt / MS_PER_FRAME;
            if(g->speed < CFG_MAX_SPEED) g->speed += CFG_ACCELERATION;
        } else {
            game_over(g);
        }

        if(meter_update(g, dt, ceilf(g->distance))) g->events |= EV_SCORE;

        if(g->invert_timer > CFG_INVERT_FADE_DURATION) {
            g->invert_timer = 0;
            g->invert_trigger = false;
            set_inverted(g, false);
        } else if(g->invert_timer > 0) {
            g->invert_timer += dt;
        } else {
            uint32_t actual = actual_distance(ceilf(g->distance));
            if(actual > 0) {
                g->invert_trigger = !(actual % CFG_INVERT_DISTANCE);
                if(g->invert_trigger && g->invert_timer == 0) {
                    g->invert_timer += dt;
                    set_inverted(g, true);
                    g->events |= EV_NIGHT;
                }
            }
        }

        /* the CSS intro animation (canvas widening) ends after 0.4 s */
        if(g->playing_intro) {
            g->intro_t += frame;
            if(g->intro_t >= INTRO_EXPAND_MS) start_game(g);
        }
    }

    if(g->playing || !g->activated) trex_update(g, dt, -1);
}

/* ---------- Input (onKeyDown / onKeyUp) ---------- */

void game_jump_down(Game* g) {
    if(g->crashed) return;
    if(!g->playing) g->playing = true;
    if(!g->trex.jumping && !g->trex.ducking) {
        g->events |= EV_JUMP;
        trex_start_jump(g, g->speed);
        g->jumps++;
    }
}

void game_jump_up(Game* g) {
    if(!g->crashed) trex_end_jump(g);
}

void game_duck_down(Game* g) {
    if(!g->playing || g->crashed) return;
    if(g->trex.jumping) {
        trex_set_speed_drop(g);
    } else if(!g->trex.ducking) {
        trex_set_duck(g, true);
        g->ducks++;
    }
}

void game_duck_up(Game* g) {
    g->trex.speed_drop = false;
    trex_set_duck(g, false);
}

void game_restart(Game* g) {
    g->running_time = 0;
    g->playing = true;
    g->crashed = false;
    g->distance = 0;
    set_speed(g, CFG_SPEED);
    /* distanceMeter.reset() */
    meter_update(g, 0, 0);
    g->achievement = false;
    /* horizon.reset() */
    g->nobs = 0;
    g->line_x[0] = 0;
    g->line_x[1] = HORIZON_SEG_W;
    g->moon_phase = 0;
    g->night_opacity = 0;
    update_night(g, false);
    trex_reset(g);
    g->events |= EV_JUMP; /* BUTTON_PRESS sound */
    /* invert(true) */
    set_inverted(g, false);
    g->invert_timer = 0;
    g->jumps = 0;
    g->ducks = 0;
}

/* ---------- Queries for the renderer / app ---------- */

uint32_t game_score(const Game* g) {
    return actual_distance(ceilf(g->distance));
}

/* CSS cubic-bezier(0, 0, 0.58, 1) = "ease-out" */
static float css_ease_out(float x) {
    if(x <= 0) return 0;
    if(x >= 1) return 1;
    float t = x;
    for(int i = 0; i < 8; i++) {
        float mt = 1 - t;
        float bx = 3 * mt * t * t * 0.58f + t * t * t;
        float dx = 3 * mt * mt * 0.0f + 6 * mt * t * (0.58f - 0.0f) + 3 * t * t * (1 - 0.58f);
        if(dx < 1e-4f) break;
        t -= (bx - x) / dx;
        if(t < 0) t = 0;
        if(t > 1) t = 1;
    }
    float mt = 1 - t;
    return 3 * mt * t * t + t * t * t;
}

float game_clip_width(const Game* g) {
    if(!g->activated) return TREX_WIDTH;
    if(g->playing_intro) {
        return TREX_WIDTH + (WORLD_W - TREX_WIDTH) * css_ease_out(g->intro_t / INTRO_EXPAND_MS);
    }
    return WORLD_W;
}

/* CSS: filter 1.5s cubic-bezier(0.65, 0.05, 0.36, 1) - close to an ease-in-out */
float game_invert_level(const Game* g) {
    float p = (g->clock - g->invert_changed) / (float)INVERT_TRANSITION_MS;
    if(p > 1) p = 1;
    if(p < 0) p = 0;
    float e = p < 0.5f ? 4 * p * p * p : 1 - powf(-2 * p + 2, 3) / 2;
    float inv = g->inverted ? e : 1 - e;
    return g->dark ? 1 - inv : inv;
}

bool game_night_sky(const Game* g) {
    return g->night_opacity > 0;
}

const DinoSprite* game_trex_sprite(const Game* g) {
    const Trex* t = &g->trex;
    if(t->status == TrexCrashed) return &SPR_TREX_CRASH;
    if(t->ducking) return t->frame ? &SPR_TREX_DUCK2 : &SPR_TREX_DUCK1;
    switch(t->status) {
    case TrexWaiting:
        return t->shows_blink ? &SPR_TREX_BLINK : &SPR_TREX_STAND;
    case TrexRunning:
        return t->frame ? &SPR_TREX_RUN2 : &SPR_TREX_RUN1;
    default:
        return &SPR_TREX_STAND;
    }
}

const DinoSprite* game_obstacle_sprite(const Obstacle* o) {
    static const DinoSprite* const small[] = {&SPR_CACTUS_SMALL1, &SPR_CACTUS_SMALL2, &SPR_CACTUS_SMALL3};
    static const DinoSprite* const large[] = {&SPR_CACTUS_LARGE1, &SPR_CACTUS_LARGE2, &SPR_CACTUS_LARGE3};
    switch(o->type) {
    case ObsCactusSmall:
        return small[o->size - 1];
    case ObsCactusLarge:
        return large[o->size - 1];
    default:
        return o->frame ? &SPR_PTERO2 : &SPR_PTERO1;
    }
}
