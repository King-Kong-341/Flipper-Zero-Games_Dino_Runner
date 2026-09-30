/*
 * App entry point: setup, main loop, cleanup.
 *
 * The game advances in fixed 60 Hz steps (like requestAnimationFrame in
 * Chrome), so its rules behave exactly like the original no matter how
 * fast the screen refreshes. The loop sleeps on the input queue: a key
 * press is handled the moment it arrives, after the game has been brought
 * up to that exact time. Menus and animations redraw at about 40 fps.
 */
#include "dino.h"

#define STEP_UNITS 50 /* one 60 Hz step = 50 units of 1/3 ms */

static void render_callback(Canvas* canvas, void* ctx) {
    App* app = ctx;
    furi_mutex_acquire(app->mutex, FuriWaitForever);
    screens_draw(app, canvas);
    furi_mutex_release(app->mutex);
}

static void input_callback(InputEvent* ev, void* ctx) {
    App* app = ctx;
    furi_message_queue_put(app->queue, ev, 0);
}

static App* app_alloc(void) {
    App* app = malloc(sizeof(App));
    memset(app, 0, sizeof(App));
    app->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    app->queue = furi_message_queue_alloc(16, sizeof(InputEvent));
    app->storage = furi_record_open(RECORD_STORAGE);
    app->notif = furi_record_open(RECORD_NOTIFICATION);
    app->gui = furi_record_open(RECORD_GUI);

    store_load(app);
    fx_init(app);

    app->view_port = view_port_alloc();
    view_port_draw_callback_set(app->view_port, render_callback, app);
    view_port_input_callback_set(app->view_port, input_callback, app);
    gui_add_view_port(app->gui, app->view_port, GuiLayerFullscreen);

    notification_message(app->notif, &sequence_display_backlight_enforce_on);
    app->running = true;
    return app;
}

static void app_free(App* app) {
    fx_deinit(app);
    notification_message(app->notif, &sequence_reset_rgb);
    notification_message(app->notif, &sequence_display_backlight_enforce_auto);

    view_port_enabled_set(app->view_port, false);
    gui_remove_view_port(app->gui, app->view_port);
    view_port_free(app->view_port);

    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_STORAGE);
    furi_message_queue_free(app->queue);
    furi_mutex_free(app->mutex);
    free(app);
}

int32_t dino_runner_app(void* p) {
    UNUSED(p);
    App* app = app_alloc();

    furi_mutex_acquire(app->mutex, FuriWaitForever);
    app->now = furi_get_tick();
    screens_start(app);
    furi_mutex_release(app->mutex);

    uint32_t last = furi_get_tick();

    while(app->running) {
        bool stepping = screens_wants_steps(app);
        uint32_t wait = stepping ? (STEP_UNITS - app->step_acc + 2) / 3 : 25;
        uint32_t fx_due = fx_next_due(app);
        if(wait > fx_due) wait = fx_due;

        InputEvent ev;
        bool got = furi_message_queue_get(app->queue, &ev, wait) == FuriStatusOk;

        furi_mutex_acquire(app->mutex, FuriWaitForever);
        uint32_t now = furi_get_tick();
        uint32_t dt = now - last;
        if(dt > 100) dt = 100; /* e.g. after a slow SD card write */
        last = now;
        app->now = now;

        screens_update(app, dt);
        bool stepped = false;
        if(screens_wants_steps(app)) {
            app->step_acc += dt * 3;
            int n = 0;
            while(app->step_acc >= STEP_UNITS && n < 6) {
                screens_step(app);
                app->step_acc -= STEP_UNITS;
                n++;
                stepped = true;
            }
            if(app->step_acc >= STEP_UNITS) app->step_acc = 0;
        } else {
            app->step_acc = 0;
        }
        if(got) screens_input(app, &ev);
        fx_update(app);

        bool redraw = stepped || app->dirty || !stepping;
        app->dirty = false;
        furi_mutex_release(app->mutex);

        if(redraw) view_port_update(app->view_port);
    }

    app_free(app);
    return 0;
}
