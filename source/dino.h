/*
 * Dino Runner for the Flipper Zero
 * --------------------------------
 * A 1:1 remake of the Chrome "No internet" dinosaur game. Rules, physics,
 * randomness and timings are ported line by line from the Chromium source
 * (components/neterror/resources/dino_game), the art is the original
 * sprite sheet at half size.
 *
 * The original plays in a 600 x 150 px canvas. The Flipper shows the same
 * world at 1/2 scale: a 256 x 150 world window (= 128 px wide). Exactly like
 * Chrome does on narrow screens, the start speed is scaled with the canvas
 * width (mobile speed coefficient).
 *
 * Module overview:
 *   dino_main.c    - app setup, main loop (60 Hz simulation), input routing
 *   dino_game.c    - the game itself, ported from the Chromium source
 *   dino_render.c  - framebuffer, sprites, pixel font, night-mode inversion
 *   dino_screens.c - boot animation, title, game, pause, menus
 *   dino_fx.c      - sound, vibration and LED effects
 *   dino_store.c   - settings, top 10 and statistics on the SD card
 *   dino_sprites.c - generated pixel art (tools/make_sprites.py)
 */
#pragma once

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <input/input.h>
#include <storage/storage.h>
#include <notification/notification.h>
#include <notification/notification_messages.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define TAG "DinoRunner"
#define APP_VERSION "1.0"

/* ---------- Screen mapping ---------- */

#define WORLD_W 256 /* visible world width (128 px at 1/2 scale) */
#define WORLD_H 150 /* original canvas height */
#define VIEW_CROP 10 /* world rows above the top screen edge */

/* ---------- Original Chromium constants ---------- */

#define FPS 60
#define MS_PER_FRAME (1000.0f / FPS)
#define DEFAULT_WIDTH 600

#define CFG_SPEED 6.0f
#define CFG_MAX_SPEED 13.0f
#define CFG_ACCELERATION 0.001f
#define CFG_MOBILE_SPEED_COEF 1.2f
#define CFG_GAP_COEF 0.6f
#define CFG_MAX_GAP_COEF 1.5f
#define CFG_CLEAR_TIME 3000.0f
#define CFG_CLOUD_FREQUENCY 0.5f
#define CFG_BG_CLOUD_SPEED 0.2f
#define CFG_MAX_CLOUDS 6
#define CFG_MAX_OBSTACLE_LENGTH 3
#define CFG_MAX_OBSTACLE_DUP 2
#define CFG_INVERT_DISTANCE 700
#define CFG_INVERT_FADE_DURATION 12000.0f
#define CFG_GAMEOVER_CLEAR_TIME 1200
#define CFG_BOTTOM_PAD 10

#define TREX_WIDTH 44
#define TREX_HEIGHT 47
#define TREX_WIDTH_DUCK 59
#define TREX_START_X 50
#define TREX_INTRO_DURATION 1500.0f
#define TREX_GRAVITY 0.6f
#define TREX_INITIAL_JUMP_VELOCITY (-10.0f)
#define TREX_DROP_VELOCITY (-5.0f)
#define TREX_MAX_JUMP_HEIGHT 30
#define TREX_MIN_JUMP_HEIGHT 30
#define TREX_SPEED_DROP_COEF 3.0f
#define TREX_BLINK_TIMING 7000
#define TREX_GROUND_Y (WORLD_H - TREX_HEIGHT - CFG_BOTTOM_PAD) /* 93 */

#define METER_COEFFICIENT 0.025f
#define METER_ACHIEVEMENT 100
#define METER_FLASH_DURATION 250.0f
#define METER_FLASH_ITERATIONS 3
#define METER_MAX_UNITS 5

#define CLOUD_WIDTH 46
#define CLOUD_MIN_GAP 100
#define CLOUD_MAX_GAP 400
#define CLOUD_MAX_SKY_LEVEL 30
#define CLOUD_MIN_SKY_LEVEL 71

#define NIGHT_FADE_SPEED 0.035f
#define NIGHT_MOON_SPEED 0.25f
#define NIGHT_STAR_SPEED 0.3f
#define NIGHT_STAR_MAX_Y 70
#define NIGHT_WIDTH 20
#define NIGHT_CONTAINER 150 /* sic: Chromium passes the canvas height here */
#define NIGHT_MOON_Y 30
#define NIGHT_PHASES 7

#define HORIZON_Y 127
#define HORIZON_SEG_W 600
#define HORIZON_BUMP_THRESHOLD 0.5f

#define INTRO_EXPAND_MS 400.0f /* CSS: intro .4s ease-out */
#define INVERT_TRANSITION_MS 1500 /* CSS: filter 1.5s transition */

#define MAX_OBSTACLES 8
#define FADE_MS 220 /* screen transition */

/* ---------- Types ---------- */

typedef struct {
    uint16_t w, h;
    int8_t ox, oy; /* world offset of the half-size art */
    const uint8_t* ink;
    const uint8_t* mask; /* white halo, may be NULL */
} DinoSprite;

typedef struct {
    int16_t x, y, w, h;
} CBox;

typedef enum {
    ObsCactusSmall,
    ObsCactusLarge,
    ObsPterodactyl,
    ObsTypeCount,
} ObsType;

typedef struct {
    ObsType type;
    float x;
    int16_t y;
    uint8_t size;
    int16_t width;
    int32_t gap;
    float speed_offset;
    bool following_created;
    bool remove;
    uint8_t frame;
    float timer;
    CBox boxes[5];
    uint8_t nboxes;
} Obstacle;

typedef struct {
    float x;
    int16_t y;
    int16_t gap;
    bool remove;
} Cloud;

typedef enum {
    TrexCrashed,
    TrexDucking,
    TrexJumping,
    TrexRunning,
    TrexWaiting,
} TrexStatus;

typedef struct {
    float x, y;
    float x_initial;
    float jump_velocity;
    bool jumping;
    bool ducking;
    bool speed_drop;
    bool reached_min_height;
    bool playing_intro;
    int jump_count;
    TrexStatus status;
    uint8_t frame;
    float timer;
    float ms_per_frame;
    float blink_delay;
    float anim_start;
    uint32_t blink_count;
    bool shows_blink; /* waiting: eyes closed right now */
} Trex;

#define EV_JUMP (1 << 0) /* button press sound */
#define EV_SCORE (1 << 1) /* every 100 points */
#define EV_HIT (1 << 2) /* game over */
#define EV_NIGHT (1 << 3) /* night falls */

typedef struct {
    /* Runner */
    bool activated;
    bool playing;
    bool crashed;
    bool playing_intro;
    float speed;
    float distance;
    float running_time;
    float clock; /* ms since init (the "timestamp") */
    float crash_clock;
    float intro_t;
    Trex trex;

    /* Horizon */
    float line_x[2];
    uint8_t line_src[2]; /* 0 = flat, 1 = bumpy */
    Obstacle obs[MAX_OBSTACLES];
    uint8_t nobs;
    uint8_t history[CFG_MAX_OBSTACLE_DUP];
    uint8_t nhistory;
    Cloud clouds[CFG_MAX_CLOUDS];
    uint8_t nclouds;

    /* Night mode */
    float night_opacity;
    uint8_t moon_phase;
    float moon_x;
    float star_x[2];
    int16_t star_y[2];
    bool draw_stars;
    bool dark; /* system dark mode (Theme: Dark) */
    bool inverted;
    bool invert_trigger;
    float invert_timer;
    float invert_changed; /* clock of the last inversion change (fade) */

    /* Distance meter */
    bool achievement;
    float flash_timer;
    int flash_iterations;
    uint8_t max_units;
    uint32_t max_score;
    uint32_t shown; /* number on screen */
    bool paint;

    /* stats of this run */
    uint32_t jumps;
    uint32_t ducks;

    uint8_t events;
    uint32_t rng;
} Game;

typedef enum {
    ScrBoot,
    ScrTitle,
    ScrGame,
    ScrSettings,
    ScrScores,
    ScrHelp,
} ScreenId;

typedef enum {
    VolLow,
    VolMid,
    VolHigh,
    VolCount,
} Volume;

#define TOP_COUNT 10

typedef struct {
    uint32_t score;
    uint16_t year;
    uint8_t month, day, hour, minute;
} ScoreEntry;

typedef struct {
    uint32_t magic;
    uint8_t version;
    uint8_t sound;
    uint8_t volume;
    uint8_t vibro;
    uint8_t led;
    uint8_t dark;
    uint8_t intro;
    uint8_t reserved;
    ScoreEntry top[TOP_COUNT];
    uint32_t games;
    uint32_t total_score;
    uint32_t jumps;
    uint32_t ducks;
    uint32_t play_seconds;
} SaveData;

typedef struct {
    uint16_t f;
    uint16_t ms;
    uint8_t vol;
} Tone;

typedef struct {
    uint8_t r, g, b;
    uint16_t ms;
    bool fade;
} LedStep;

#define FX_MAX_TONES 16
#define FX_MAX_VIB 12
#define FX_MAX_LED 8

typedef struct {
    Tone tones[FX_MAX_TONES];
    uint8_t tone_n, tone_i;
    uint32_t tone_end;
    bool tone_busy;
    bool speaker;
    uint32_t speaker_retry;

    uint16_t vib[FX_MAX_VIB];
    uint8_t vib_n, vib_i;
    uint32_t vib_end;
    bool vib_busy;

    LedStep led[FX_MAX_LED];
    uint8_t led_n, led_i;
    uint32_t led_start;
    bool led_busy;
} Fx;

typedef struct {
    FuriMutex* mutex;
    FuriMessageQueue* queue;
    ViewPort* view_port;
    Gui* gui;
    NotificationApp* notif;
    Storage* storage;
    bool running;
    uint32_t now;

    ScreenId screen;
    uint32_t screen_t;
    uint32_t fade_t;
    bool fading;

    SaveData save;
    Fx fx;
    Game game;
    uint8_t fb[128 * 64 / 8];

    uint32_t step_acc; /* 1/3 ms units until the next 60 Hz step */
    bool dirty;

    /* menus */
    uint8_t title_sel;
    bool paused;
    uint8_t pause_sel;
    uint8_t set_sel, set_top;
    bool confirm;
    uint8_t confirm_sel;
    uint8_t scores_tab;
    uint8_t scores_top;
    uint8_t help_page;
    uint8_t boot_fired;

    /* game */
    float title_fade; /* title UI fading out after PLAY (1 -> 0) */
    bool game_over_handled;
    int8_t new_rank; /* place in the top 10 of the last run, -1 = none */
    uint32_t run_start_ms;
} App;

/* ---------- dino_game.c ---------- */

void game_init(Game* g, bool dark, uint32_t seed);
void game_step(Game* g);
void game_jump_down(Game* g);
void game_jump_up(Game* g);
void game_duck_down(Game* g);
void game_duck_up(Game* g);
void game_restart(Game* g);
uint32_t game_score(const Game* g);
float game_clip_width(const Game* g);
float game_invert_level(const Game* g);
bool game_night_sky(const Game* g);
const DinoSprite* game_trex_sprite(const Game* g);
const DinoSprite* game_obstacle_sprite(const Obstacle* o);

/* ---------- dino_render.c ---------- */

void fb_clear(uint8_t* fb, bool black);
void fb_px(uint8_t* fb, int x, int y, bool black);
void fb_box(uint8_t* fb, int x, int y, int w, int h, bool black);
void fb_sprite(uint8_t* fb, const DinoSprite* s, int sx, int sy, int clip_x, uint8_t opacity);
void fb_world_sprite(uint8_t* fb, const DinoSprite* s, float wx, float wy, int clip_x, uint8_t opacity);
int fb_text(uint8_t* fb, int x, int y, const char* s, int pitch, int scale, bool black);
int fb_text_width(const char* s, int pitch, int scale);
void fb_invert(uint8_t* fb, uint8_t level);
void render_game(uint8_t* fb, const Game* g, uint32_t high_score, bool show_hud, bool game_over_panel);
void render_blit(Canvas* canvas, const uint8_t* fb);
void render_fade(Canvas* canvas, int x, int y, int w, int h, uint8_t lvl, bool black);

/* ---------- dino_sprites.c (generated) ---------- */

extern const DinoSprite SPR_TREX_STAND, SPR_TREX_BLINK, SPR_TREX_RUN1, SPR_TREX_RUN2,
    SPR_TREX_CRASH, SPR_TREX_DUCK1, SPR_TREX_DUCK2, SPR_PTERO1, SPR_PTERO2, SPR_CACTUS_SMALL1,
    SPR_CACTUS_SMALL2, SPR_CACTUS_SMALL3, SPR_CACTUS_LARGE1, SPR_CACTUS_LARGE2,
    SPR_CACTUS_LARGE3, SPR_CLOUD, SPR_STAR1, SPR_STAR2, SPR_MOON0, SPR_MOON1, SPR_MOON2,
    SPR_MOON3, SPR_MOON4, SPR_MOON5, SPR_MOON6, SPR_HORIZON0, SPR_HORIZON1, SPR_RESTART;
extern const char FONT_CHARS[];
extern const uint8_t FONT_ROWS[][7];

/* ---------- dino_screens.c ---------- */

void screens_start(App* app);
void screens_draw(App* app, Canvas* canvas);
void screens_update(App* app, uint32_t dt);
void screens_step(App* app);
bool screens_wants_steps(App* app);
void screens_input(App* app, const InputEvent* ev);
void screens_enter(App* app, ScreenId s, bool fade);

/* ---------- dino_fx.c ---------- */

void fx_init(App* app);
void fx_deinit(App* app);
void fx_update(App* app);
uint32_t fx_next_due(App* app);
void fx_stop_all(App* app);
void fx_jump(App* app);
void fx_score(App* app);
void fx_hit(App* app);
void fx_new_best(App* app);
void fx_night(App* app);
void fx_nav(App* app);
void fx_select(App* app);
void fx_back(App* app);
void fx_toggle(App* app, bool on);
void fx_pause(App* app);
void fx_boot_tick(App* app, uint8_t k);
void fx_boot_fail(App* app);
void fx_test_vibro(App* app);
void fx_test_led(App* app);
void fx_test_volume(App* app);

/* ---------- dino_store.c ---------- */

void store_load(App* app);
void store_save(App* app);
void store_reset_scores(App* app);
int store_add_score(App* app, uint32_t score);
uint32_t store_best(const App* app);
