/*
 * Settings, top 10 and statistics, stored as one small binary file:
 *   /ext/apps_data/dino_runner/dino.sav
 * A magic number + version guard against old or damaged files; anything
 * unreadable silently falls back to the defaults.
 */
#include "dino.h"

#define SAVE_PATH APP_DATA_PATH("dino.sav")
#define SAVE_MAGIC 0x314F4E44u /* "DNO1" */
#define SAVE_VERSION 1

static void defaults(SaveData* s) {
    memset(s, 0, sizeof(SaveData));
    s->magic = SAVE_MAGIC;
    s->version = SAVE_VERSION;
    s->sound = 1;
    s->volume = VolMid;
    s->vibro = 1;
    s->led = 1;
    s->dark = 0;
    s->intro = 1;
}

static void sanitize(SaveData* s) {
    if(s->volume >= VolCount) s->volume = VolMid;
    s->sound = s->sound ? 1 : 0;
    s->vibro = s->vibro ? 1 : 0;
    s->led = s->led ? 1 : 0;
    s->dark = s->dark ? 1 : 0;
    s->intro = s->intro ? 1 : 0;
}

void store_load(App* app) {
    SaveData tmp;
    defaults(&app->save);
    File* file = storage_file_alloc(app->storage);
    if(storage_file_open(file, SAVE_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        size_t n = storage_file_read(file, &tmp, sizeof(tmp));
        if(n == sizeof(tmp) && tmp.magic == SAVE_MAGIC && tmp.version == SAVE_VERSION) {
            sanitize(&tmp);
            app->save = tmp;
        }
    }
    storage_file_close(file);
    storage_file_free(file);
}

void store_save(App* app) {
    storage_common_mkdir(app->storage, APP_DATA_PATH(""));
    File* file = storage_file_alloc(app->storage);
    if(storage_file_open(file, SAVE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
        storage_file_write(file, &app->save, sizeof(SaveData));
    } else {
        FURI_LOG_W(TAG, "Could not write %s", SAVE_PATH);
    }
    storage_file_close(file);
    storage_file_free(file);
}

void store_reset_scores(App* app) {
    SaveData* s = &app->save;
    memset(s->top, 0, sizeof(s->top));
    s->games = 0;
    s->total_score = 0;
    s->jumps = 0;
    s->ducks = 0;
    s->play_seconds = 0;
    store_save(app);
}

uint32_t store_best(const App* app) {
    return app->save.top[0].score;
}

/* Inserts a score into the top 10. Returns its place (0-9) or -1. */
int store_add_score(App* app, uint32_t score) {
    if(score == 0) return -1;
    ScoreEntry* top = app->save.top;
    int place = -1;
    for(int i = 0; i < TOP_COUNT; i++) {
        if(score > top[i].score) {
            place = i;
            break;
        }
    }
    if(place < 0) return -1;
    memmove(&top[place + 1], &top[place], sizeof(ScoreEntry) * (TOP_COUNT - 1 - place));
    DateTime dt;
    furi_hal_rtc_get_datetime(&dt);
    top[place].score = score;
    top[place].year = dt.year;
    top[place].month = dt.month;
    top[place].day = dt.day;
    top[place].hour = dt.hour;
    top[place].minute = dt.minute;
    return place;
}
