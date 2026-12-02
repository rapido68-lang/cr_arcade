/* main_sdl.c -- SDL2 front-end.
 *
 * Runs the translated program: power-on, high score screen, demonstration,
 * coins and the complete game; adds game controllers, full screen, pause, an
 * options menu and a high score table that is kept on disk.
 *
 *              keyboard            controller
 *   joystick   arrows              d-pad, left stick
 *   coin       5 (9 service)       Back
 *   start      1, 2                Start (1 player), Y (2 players)
 *   pause      P                   Start during a game
 *   menu       Tab, F1             X
 *   other      F11 or Alt+Enter full screen, + and - volume,
 *              F2 reset, Esc quit
 *   attract    F3 demonstration game now, Shift+F3 from its beginning
 *              (between games only)
 *
 * usage: crush [--data DIR] [--gallery [--view 0..2]] [--smoke]
 *        crush --shot out.png [--frames N] [--coin F] [--start F] [--autoplay]
 *              [--menu] [--data DIR]
 */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cr_assets.h"
#include "cr_demo.h"
#include "cr_gallery.h"
#include "cr_game.h"
#include "cr_platform.h"
#include "cr_ramdefs.h"
#include "cr_showcase.h"
#include "cr_sound.h"
#include "cr_system.h"
#include "cr_ui.h"
#include "png_write.h"

#define RATE       48000
#define MAX_PADS   4
#define STICK_DEAD 14000

/* The cabinet's switches, as one set of buttons: set while pressed. The low
 * four are the joystick bits of IN0. */
enum {
    BTN_UP = 0x01, BTN_LEFT = 0x02, BTN_RIGHT = 0x04, BTN_DOWN = 0x08,
    BTN_COIN = 0x10, BTN_SERVICE = 0x20, BTN_START1 = 0x40, BTN_START2 = 0x80
};

/* ----------------------------------------------------------------- session */

enum phase { PHASE_BOOT, PHASE_RUN };

typedef struct {
    cr_machine m;
    enum phase phase;
    int      boot_left;
} session;

typedef struct {
    SDL_GameController *handle;
    int                 x, y;           /* left stick                     */
    int                 horizontal;     /* axis the stick is read on      */
} pad;

typedef struct {
    const cr_assets  *assets;
    session           game;
    SDL_Window       *window;
    SDL_Renderer     *renderer;
    SDL_Texture      *texture;
    SDL_AudioDeviceID audio;
    cr_wsg            wsg;
    double            next, samples_due;
    int               gallery, running, reset_wanted, paused;
    enum cr_view      view;

    cr_settings       settings;
    int               persist;          /* files are read and written     */
    char              settings_path[1024], records_path[2][1024];
    uint8_t           records[2][CR_RECORDS_SIZE];  /* classic and extra  */
    int               records_loaded;   /* ...and in the running machine  */

    cr_menu           menu;
    int               menu_open;

    pad               pads[MAX_PADS];
    cr_stick          stick;
    uint8_t           tap;              /* pressed within this frame      */
    int               demo_next;        /* script F3 shows next, from 0   */

    char              note[32];         /* short on screen message        */
    int               note_frames;
    uint32_t          fb[CR_SCREEN_W * CR_SCREEN_H];
} app;

static app the_app;

/* ------------------------------------------------------- saved information */

static void note(app *p, const char *text)
{
    snprintf(p->note, sizeof p->note, "%s", text);
    p->note_frames = 90;
}

static void save_settings(app *p)
{
    if (p->persist && cr_settings_save(&p->settings, p->settings_path))
        fprintf(stderr, "cannot write %s\n", p->settings_path);
}

/* the table of the mode the machine is running */
static void save_records(app *p)
{
    int mode = p->game.m.extra_boards;

    if (p->persist
        && cr_records_save(p->records[mode], p->records_path[mode]))
        fprintf(stderr, "cannot write %s\n", p->records_path[mode]);
}

/* Save the table when it changes. While initials are being typed it waits,
 * unless this is the last chance (`final`). */
static void records_sync(app *p, int final)
{
    cr_machine *m = &p->game.m;
    uint8_t now[CR_RECORDS_SIZE];

    if (!p->records_loaded || (!final && RAM(m, R_ENTRY) != 0))
        return;
    cr_records_get(m, now);
    if (memcmp(now, p->records[m->extra_boards], sizeof now)
        && cr_records_valid(now)) {
        memcpy(p->records[m->extra_boards], now, sizeof now);
        save_records(p);
    }
}

static void erase_records(app *p)
{
    uint8_t *table = p->records[p->game.m.extra_boards];

    cr_records_default(table, p->assets->program);
    if (p->records_loaded)
        cr_records_put(&p->game.m, table);
    save_records(p);
    note(p, "HIGH SCORES ERASED");
}

/* Where the files live: --data, or the user's application data folder. */
static void open_data(app *p, const char *dir)
{
    char *own = dir ? NULL : SDL_GetPrefPath("cr_arcade", "CrushRoller");
    const char *base = dir ? dir : own;

    if (!base) {
        fprintf(stderr, "no folder for settings: %s\n", SDL_GetError());
        return;
    }
    const char *sep = dir ? "/" : "";
    snprintf(p->settings_path, sizeof p->settings_path, "%s%scrush.ini",
             base, sep);
    snprintf(p->records_path[0], sizeof p->records_path[0],
             "%s%srecords.dat", base, sep);
    snprintf(p->records_path[1], sizeof p->records_path[1],
             "%s%srecords_extra.dat", base, sep);
    SDL_free(own);
    p->persist = 1;
    cr_settings_load(&p->settings, p->settings_path);
    for (int mode = 0; mode < 2; mode++)
        cr_records_load(p->records[mode], p->records_path[mode]);
}

static void session_reset(app *p, void (*wait_frame)(cr_machine *))
{
    session *s = &p->game;

    records_sync(p, 1);
    p->records_loaded = 0;
    cr_machine_init(&s->m, p->assets->program);
    s->m.dsw1 = cr_settings_dsw(&p->settings);
    s->m.extra_boards = p->settings.extra;
    s->m.show.seed = (uint32_t)SDL_GetPerformanceCounter();
    if (s->m.extra_boards)
        note(p, "EXTRA MODE");
    s->m.wait_frame = wait_frame;
    cr_boot_screen(&s->m);
    s->phase = PHASE_BOOT;
    s->boot_left = CR_BOOT_FRAMES;
}

static void session_frame(app *p)
{
    session *s = &p->game;

    switch (s->phase) {
    case PHASE_BOOT:                    /* interrupts are still off */
        if (--s->boot_left <= 0) {
            s->phase = PHASE_RUN;
            cr_boot(&s->m);
            cr_records_put(&s->m, p->records[s->m.extra_boards]);
            p->records_loaded = 1;
        }
        break;
    case PHASE_RUN:
        cr_interrupt(&s->m);
        cr_main_step(&s->m);
        records_sync(p, 0);
        break;
    }
}

/* ------------------------------------------------------------------- video */

static void draw(app *p)
{
    if (p->gallery)
        cr_gallery_render(&p->game.m, p->assets, p->view, p->fb);
    else
        cr_video_render(&p->game.m, p->assets, p->fb);

    if (p->menu_open) {
        cr_menu_draw(&p->menu, &p->settings,
                     cr_settings_dsw(&p->settings) != p->game.m.dsw1
                     || p->settings.extra != p->game.m.extra_boards,
                     p->assets, p->fb);
    } else if (p->paused) {
        cr_text_box(p->fb, 10, 16, 7, 3);
        cr_text_draw(p->assets, p->fb, 11, 17, "PAUSE", 0xffffe000u);
    }
    if (p->note_frames > 0) {
        int n = (int)strlen(p->note);
        int col = (CR_SCREEN_W / 8 - n) / 2;

        cr_text_box(p->fb, col - 1, 33, n + 2, 1);
        cr_text_draw(p->assets, p->fb, col, 33, p->note, 0xffffffffu);
    }
}

static void flip(app *p)
{
    draw(p);
    if (p->note_frames > 0)
        p->note_frames--;
    SDL_UpdateTexture(p->texture, NULL, p->fb, CR_SCREEN_W * sizeof p->fb[0]);
    SDL_RenderClear(p->renderer);
    SDL_RenderCopy(p->renderer, p->texture, NULL, NULL);
    SDL_RenderPresent(p->renderer);
}

static void apply_video(app *p)
{
    int full = p->settings.fullscreen;

    if (SDL_SetWindowFullscreen(p->window,
                                full ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0))
        fprintf(stderr, "full screen: %s\n", SDL_GetError());
    SDL_RenderSetIntegerScale(p->renderer,
                              p->settings.integer_scale ? SDL_TRUE : SDL_FALSE);
    SDL_ShowCursor(full ? SDL_DISABLE : SDL_ENABLE);
}

static double seconds(void)
{
    return SDL_GetPerformanceCounter()
           / (double)SDL_GetPerformanceFrequency();
}

/* Output one video frame of sound and picture, then wait for its time. */
static void present(app *p)
{
    static int16_t pcm[RATE / 50];

    p->samples_due += RATE / CR_FRAME_HZ;
    int count = (int)p->samples_due;
    p->samples_due -= count;
    cr_wsg_render(&p->wsg, &p->game.m, p->assets, pcm, count);
    for (int i = 0; i < count; i++)
        pcm[i] = (int16_t)(pcm[i] * p->settings.volume / CR_VOLUME_MAX);
    /* drop a frame of audio rather than let latency grow */
    if (p->audio && SDL_GetQueuedAudioSize(p->audio) < RATE / 8 * sizeof pcm[0])
        SDL_QueueAudio(p->audio, pcm, (Uint32)(count * sizeof pcm[0]));

    flip(p);

    p->next += 1.0 / CR_FRAME_HZ;
    double wait = p->next - seconds();
    if (wait > 0)
        SDL_Delay((Uint32)(wait * 1000));
    else if (wait < -0.25)
        p->next -= wait;                        /* fell far behind       */
}

/* ------------------------------------------------------------------- input */

static void toggle_fullscreen(app *p)
{
    p->settings.fullscreen = !p->settings.fullscreen;
    apply_video(p);
    save_settings(p);
}

static void change_volume(app *p, int by)
{
    char text[16];
    int v = p->settings.volume + by;

    if (v >= 0 && v <= CR_VOLUME_MAX && v != p->settings.volume) {
        p->settings.volume = v;
        save_settings(p);
    }
    snprintf(text, sizeof text, "VOLUME %d", p->settings.volume);
    note(p, text);
}

/* F3: look at the attract without waiting for it. With `play`, straight to the
 * game the machine plays by itself, in the extra mode one script after another;
 * otherwise from the beginning. Never at the cost of a game or of credits. */
static void show_attract(app *p, int play)
{
    session *s = &p->game;
    cr_machine *m = &s->m;
    int script = 0;
    char text[32];

    if (s->phase == PHASE_RUN && (RAM(m, R_MODE) & 3)) {
        note(p, "NOT DURING A GAME");
        return;
    }
    if (!(m->dsw1 & 3)) {                       /* it never shows then   */
        note(p, "NOT IN FREE PLAY");
        return;
    }
    if (s->phase == PHASE_RUN && RAM(m, R_CREDITS)) {
        note(p, "NOT WITH CREDITS");
        return;
    }
    records_sync(p, 1);
    if (play && m->extra_boards) {
        script = p->demo_next % cr_showcase_count() + 1;
        p->demo_next = script;
        snprintf(text, sizeof text, "DEMO %d OF %d", script,
                 cr_showcase_count());
    } else {
        snprintf(text, sizeof text, play ? "DEMO" : "ATTRACT");
    }
    cr_attract_start(m, play, script);
    s->phase = PHASE_RUN;
    cr_records_put(m, p->records[m->extra_boards]);
    p->records_loaded = 1;
    p->paused = 0;
    note(p, text);
}

static void open_menu(app *p)
{
    cr_menu_open(&p->menu);
    p->menu_open = 1;
}

static void menu_key(app *p, enum cr_menu_key key)
{
    int fullscreen = p->settings.fullscreen, scale = p->settings.integer_scale;

    switch (cr_menu_press(&p->menu, &p->settings, key)) {
    case CR_EVENT_NONE:
        break;
    case CR_EVENT_CHANGED:
        if (p->settings.fullscreen != fullscreen
            || p->settings.integer_scale != scale)
            apply_video(p);
        save_settings(p);
        break;
    case CR_EVENT_CLOSE:
        p->menu_open = 0;
        break;
    case CR_EVENT_RESET:
        p->menu_open = p->paused = 0;
        p->reset_wanted = 1;
        break;
    case CR_EVENT_ERASE:
        erase_records(p);
        break;
    case CR_EVENT_QUIT:
        p->running = 0;
        break;
    }
}

static void key_down(app *p, const SDL_KeyboardEvent *e)
{
    SDL_Keycode key = e->keysym.sym;
    int enter = key == SDLK_RETURN || key == SDLK_KP_ENTER;

    if (e->repeat && !p->menu_open)
        return;
    if (key == SDLK_F11 || (enter && (e->keysym.mod & KMOD_ALT))) {
        if (!e->repeat)
            toggle_fullscreen(p);
        return;
    }
    if (p->menu_open) {
        if (key == SDLK_UP)          menu_key(p, CR_KEY_UP);
        else if (key == SDLK_DOWN)   menu_key(p, CR_KEY_DOWN);
        else if (key == SDLK_LEFT)   menu_key(p, CR_KEY_LEFT);
        else if (key == SDLK_RIGHT)  menu_key(p, CR_KEY_RIGHT);
        else if (e->repeat)          return;
        else if (enter || key == SDLK_SPACE)
            menu_key(p, CR_KEY_ACCEPT);
        else if (key == SDLK_ESCAPE || key == SDLK_BACKSPACE)
            menu_key(p, CR_KEY_BACK);
        else if (key == SDLK_TAB || key == SDLK_F1)
            p->menu_open = 0;
        return;
    }
    if (key == SDLK_ESCAPE) {
        p->running = 0;
    } else if (key == SDLK_PLUS || key == SDLK_EQUALS || key == SDLK_KP_PLUS) {
        change_volume(p, 1);
    } else if (key == SDLK_MINUS || key == SDLK_KP_MINUS) {
        change_volume(p, -1);
    } else if (p->gallery) {
        cr_gallery_key(&p->game.m, &p->view, (int)key);
    } else if (key == SDLK_TAB || key == SDLK_F1) {
        open_menu(p);
    } else if (key == SDLK_p) {
        p->paused = !p->paused;
    } else if (key == SDLK_F3) {
        show_attract(p, !(e->keysym.mod & KMOD_SHIFT));
    } else if (key == SDLK_F2) {
        p->reset_wanted = 1;
        p->paused = 0;
    } else {
        switch (e->keysym.scancode) {   /* a tap shorter than a frame */
        case SDL_SCANCODE_UP:    p->tap |= BTN_UP;      break;
        case SDL_SCANCODE_LEFT:  p->tap |= BTN_LEFT;    break;
        case SDL_SCANCODE_RIGHT: p->tap |= BTN_RIGHT;   break;
        case SDL_SCANCODE_DOWN:  p->tap |= BTN_DOWN;    break;
        case SDL_SCANCODE_5:     p->tap |= BTN_COIN;    break;
        case SDL_SCANCODE_9:     p->tap |= BTN_SERVICE; break;
        case SDL_SCANCODE_1:     p->tap |= BTN_START1;  break;
        case SDL_SCANCODE_2:     p->tap |= BTN_START2;  break;
        default:                 break;
        }
    }
}

static int playing(const app *p)
{
    return p->game.phase == PHASE_RUN && (RAM(&p->game.m, R_MODE) & 3);
}

static void pad_button(app *p, int button)
{
    if (p->menu_open) {
        switch (button) {
        case SDL_CONTROLLER_BUTTON_DPAD_UP:    menu_key(p, CR_KEY_UP);     break;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN:  menu_key(p, CR_KEY_DOWN);   break;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT:  menu_key(p, CR_KEY_LEFT);   break;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: menu_key(p, CR_KEY_RIGHT);  break;
        case SDL_CONTROLLER_BUTTON_A:          menu_key(p, CR_KEY_ACCEPT); break;
        case SDL_CONTROLLER_BUTTON_B:          menu_key(p, CR_KEY_BACK);   break;
        case SDL_CONTROLLER_BUTTON_X:
        case SDL_CONTROLLER_BUTTON_START:      p->menu_open = 0;           break;
        default:                               break;
        }
        return;
    }
    if (p->gallery)
        return;
    switch (button) {
    case SDL_CONTROLLER_BUTTON_DPAD_UP:    p->tap |= BTN_UP;     break;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:  p->tap |= BTN_LEFT;   break;
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: p->tap |= BTN_RIGHT;  break;
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN:  p->tap |= BTN_DOWN;   break;
    case SDL_CONTROLLER_BUTTON_BACK:       p->tap |= BTN_COIN;   break;
    case SDL_CONTROLLER_BUTTON_Y:          p->tap |= BTN_START2; break;
    case SDL_CONTROLLER_BUTTON_X:          open_menu(p);         break;
    case SDL_CONTROLLER_BUTTON_START:
        if (p->paused || playing(p))
            p->paused = !p->paused;
        else
            p->tap |= BTN_START1;
        break;
    default:
        break;
    }
}

static pad *find_pad(app *p, SDL_JoystickID id)
{
    for (int i = 0; i < MAX_PADS; i++)
        if (p->pads[i].handle
            && SDL_JoystickInstanceID(
                   SDL_GameControllerGetJoystick(p->pads[i].handle)) == id)
            return &p->pads[i];
    return NULL;
}

static void pad_added(app *p, int device)
{
    if (find_pad(p, SDL_JoystickGetDeviceInstanceID(device)))
        return;
    for (int i = 0; i < MAX_PADS; i++)
        if (!p->pads[i].handle) {
            memset(&p->pads[i], 0, sizeof p->pads[i]);
            p->pads[i].handle = SDL_GameControllerOpen(device);
            if (p->pads[i].handle)
                note(p, "CONTROLLER CONNECTED");
            return;
        }
}

/* The direction a stick points to, one axis at a time; near a diagonal it
 * stays on its axis until the other one is clearly larger. */
static uint8_t stick_direction(pad *g)
{
    int ax = abs(g->x), ay = abs(g->y);

    if (ax < STICK_DEAD && ay < STICK_DEAD)
        return 0;
    if (g->horizontal ? ay > ax + ax / 4 : ax > ay + ay / 4)
        g->horizontal = !g->horizontal;
    if (g->horizontal)
        return g->x < 0 ? BTN_LEFT : BTN_RIGHT;
    return g->y < 0 ? BTN_UP : BTN_DOWN;
}

static void pad_axis(app *p, const SDL_ControllerAxisEvent *e)
{
    pad *g = find_pad(p, e->which);
    uint8_t before, after;

    if (!g || (e->axis != SDL_CONTROLLER_AXIS_LEFTX
               && e->axis != SDL_CONTROLLER_AXIS_LEFTY))
        return;
    before = stick_direction(g);
    if (e->axis == SDL_CONTROLLER_AXIS_LEFTX)
        g->x = e->value;
    else
        g->y = e->value;
    after = stick_direction(g);
    if (after == before || !after)
        return;
    if (p->menu_open)
        menu_key(p, after == BTN_UP ? CR_KEY_UP
                    : after == BTN_DOWN ? CR_KEY_DOWN
                    : after == BTN_LEFT ? CR_KEY_LEFT : CR_KEY_RIGHT);
    else
        p->tap |= after;
}

static void poll_events(app *p)
{
    SDL_Event e;

    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_QUIT:
            p->running = 0;
            break;
        case SDL_KEYDOWN:
            key_down(p, &e.key);
            break;
        case SDL_CONTROLLERDEVICEADDED:
            pad_added(p, e.cdevice.which);
            break;
        case SDL_CONTROLLERDEVICEREMOVED: {
            pad *g = find_pad(p, e.cdevice.which);
            if (g) {
                SDL_GameControllerClose(g->handle);
                g->handle = NULL;
                note(p, "CONTROLLER DISCONNECTED");
                if (!p->gallery && playing(p))
                    p->paused = 1;
            }
            break;
        }
        case SDL_CONTROLLERBUTTONDOWN:
            pad_button(p, e.cbutton.button);
            break;
        case SDL_CONTROLLERAXISMOTION:
            pad_axis(p, &e.caxis);
            break;
        default:
            break;
        }
    }
}

/* Everything held down right now, from the keyboard and every controller. */
static uint8_t held_buttons(app *p)
{
    static const struct { SDL_Scancode key; uint8_t bit; } keys[] = {
        {SDL_SCANCODE_UP,    BTN_UP},    {SDL_SCANCODE_LEFT,  BTN_LEFT},
        {SDL_SCANCODE_RIGHT, BTN_RIGHT}, {SDL_SCANCODE_DOWN,  BTN_DOWN},
        {SDL_SCANCODE_5,     BTN_COIN},  {SDL_SCANCODE_9,     BTN_SERVICE},
        {SDL_SCANCODE_1,     BTN_START1}, {SDL_SCANCODE_2,    BTN_START2},
    };
    static const struct { SDL_GameControllerButton button; uint8_t bit; }
    buttons[] = {
        {SDL_CONTROLLER_BUTTON_DPAD_UP,    BTN_UP},
        {SDL_CONTROLLER_BUTTON_DPAD_LEFT,  BTN_LEFT},
        {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, BTN_RIGHT},
        {SDL_CONTROLLER_BUTTON_DPAD_DOWN,  BTN_DOWN},
    };
    const Uint8 *state = SDL_GetKeyboardState(NULL);
    uint8_t held = 0;

    for (size_t i = 0; i < sizeof keys / sizeof keys[0]; i++)
        if (state[keys[i].key])
            held |= keys[i].bit;
    for (int n = 0; n < MAX_PADS; n++) {
        pad *g = &p->pads[n];
        if (!g->handle)
            continue;
        for (size_t i = 0; i < sizeof buttons / sizeof buttons[0]; i++)
            if (SDL_GameControllerGetButton(g->handle, buttons[i].button))
                held |= buttons[i].bit;
        held |= stick_direction(g);
    }
    return held;
}

static void read_controls(app *p, cr_machine *m)
{
    uint8_t pressed = held_buttons(p) | p->tap;
    uint8_t direction = cr_stick_filter(&p->stick, pressed & 0x0f);

    m->in0 = (uint8_t)(0xef & ~direction);          /* switches close to 0 */
    m->in1 = 0x6f;
    if (pressed & BTN_COIN)    m->in0 &= (uint8_t)~0x20;
    if (pressed & BTN_SERVICE) m->in0 &= (uint8_t)~0x80;
    if (pressed & BTN_START1)  m->in1 &= (uint8_t)~0x20;
    if (pressed & BTN_START2)  m->in1 &= (uint8_t)~0x40;
}

/* While paused or in the menu the game stands still and is silent. */
static void hold(app *p)
{
    if (!p->running || !(p->paused || p->menu_open))
        return;
    if (p->audio)
        SDL_ClearQueuedAudio(p->audio);
    while (p->running && (p->paused || p->menu_open)) {
        poll_events(p);
        flip(p);
        SDL_Delay(15);
    }
    p->tap = 0;
    p->next = seconds();
}

/* The program waits for interrupts in the middle of a step (points shown after
 * a squash, the dissolve between levels): keep the window alive meanwhile. */
static void wait_frame(cr_machine *m)
{
    app *p = &the_app;

    if (p->running) {
        p->tap = 0;
        poll_events(p);
        hold(p);
        read_controls(p, m);
    }
    cr_interrupt(m);
    if (p->running)
        present(p);
}

/* ------------------------------------------------------------------ window */

static int open_window(app *p)
{
    SDL_Rect area;
    int scale = 3;

    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO) != 0) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0)
        fprintf(stderr, "no controllers: %s\n", SDL_GetError());
    if (SDL_GetDisplayUsableBounds(0, &area) == 0) {
        /* the largest whole scale that leaves room for the title bar */
        scale = (area.h - 40) / CR_SCREEN_H;
        if (scale > area.w / CR_SCREEN_W)
            scale = area.w / CR_SCREEN_W;
        scale = scale < 1 ? 1 : scale > 4 ? 4 : scale;
    }
    p->window = SDL_CreateWindow("Crush Roller - port nativo",
        SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
        CR_SCREEN_W * scale, CR_SCREEN_H * scale, SDL_WINDOW_RESIZABLE);
    p->renderer = p->window ? SDL_CreateRenderer(p->window, -1, 0) : NULL;
    p->texture = p->renderer ? SDL_CreateTexture(p->renderer,
        SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING,
        CR_SCREEN_W, CR_SCREEN_H) : NULL;
    if (!p->texture) {
        fprintf(stderr, "SDL video: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetWindowMinimumSize(p->window, CR_SCREEN_W, CR_SCREEN_H);
    SDL_RenderSetLogicalSize(p->renderer, CR_SCREEN_W, CR_SCREEN_H);
    apply_video(p);

    SDL_AudioSpec want;
    SDL_zero(want);
    want.freq = RATE;
    want.format = AUDIO_S16SYS;
    want.channels = 1;
    want.samples = 512;
    p->audio = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
    if (p->audio)
        SDL_PauseAudioDevice(p->audio, 0);
    else
        fprintf(stderr, "no audio: %s\n", SDL_GetError());

    cr_wsg_init(&p->wsg, RATE);
    p->next = seconds();
    return 0;
}

static void close_window(app *p)
{
    for (int i = 0; i < MAX_PADS; i++)
        if (p->pads[i].handle)
            SDL_GameControllerClose(p->pads[i].handle);
    if (p->audio)
        SDL_CloseAudioDevice(p->audio);
    SDL_DestroyTexture(p->texture);
    SDL_DestroyRenderer(p->renderer);
    SDL_DestroyWindow(p->window);
    SDL_Quit();
}

/* One turn of the main loop. */
static void app_frame(app *p)
{
    p->tap = 0;
    poll_events(p);
    hold(p);
    if (!p->running)
        return;
    if (p->reset_wanted) {
        p->reset_wanted = 0;
        session_reset(p, wait_frame);
    }
    if (p->gallery) {
        cr_sound_frame(&p->game.m);
        cr_frame_counter_tick(&p->game.m);
    } else {
        read_controls(p, &p->game.m);
        session_frame(p);
    }
    present(p);
}

/* ------------------------------------------------------------------- tools */

static int save_shot(const char *path, const uint32_t *fb)
{
    static uint8_t rgb[CR_SCREEN_W * CR_SCREEN_H * 3];

    for (int i = 0; i < CR_SCREEN_W * CR_SCREEN_H; i++) {
        rgb[i * 3] = (uint8_t)(fb[i] >> 16);
        rgb[i * 3 + 1] = (uint8_t)(fb[i] >> 8);
        rgb[i * 3 + 2] = (uint8_t)fb[i];
    }
    return png_write_rgb(path, rgb, CR_SCREEN_W, CR_SCREEN_H);
}

/* Run `frames` frames without a window, with scripted controls. */
static void run_headless(app *p, int frames, int coin_at, int start_at,
                         int autoplay)
{
    static const uint8_t path[] = {0x02, 0x08, 0x04, 0x01};
    cr_machine *m = &p->game.m;

    for (int f = 0; f < frames; f++) {
        m->in0 = (uint8_t)(coin_at >= 0 && f >= coin_at && f < coin_at + 4
                           ? 0xcf : 0xef);
        m->in1 = (uint8_t)(start_at >= 0 && f >= start_at && f < start_at + 4
                           ? 0x4f : 0x6f);
        if (autoplay && f > start_at + 4)           /* wander about      */
            m->in0 &= (uint8_t)~path[(f / 70 + f / 330) % 4];
        session_frame(p);
    }
}

/* assets/ next to the project, also when started from build/ */
static int load_assets(cr_assets *a)
{
    char path[1024] = "assets/gfx.dat";
    FILE *probe = fopen(path, "rb");

    if (probe) {
        fclose(probe);
    } else {
        char *base = SDL_GetBasePath();
        if (base) {
            snprintf(path, sizeof path, "%s../assets/gfx.dat", base);
            SDL_free(base);
        }
    }
    return cr_assets_load(a, path);
}

int main(int argc, char **argv)
{
    static cr_assets assets;
    app *p = &the_app;
    const char *shot = NULL, *data = NULL;
    int smoke = 0, shot_frames = 0, coin_at = -1, start_at = -1, autoplay = 0;
    int menu = 0;

    p->view = CR_VIEW_BOARD;
    for (int i = 1; i < argc; i++) {
        const char *next = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(argv[i], "--smoke"))                  smoke = 1;
        else if (!strcmp(argv[i], "--gallery"))           p->gallery = 1;
        else if (!strcmp(argv[i], "--autoplay"))          autoplay = 1;
        else if (!strcmp(argv[i], "--menu"))              menu = 1;
        else if (!strcmp(argv[i], "--data") && next)      data = argv[++i];
        else if (!strcmp(argv[i], "--shot") && next)      shot = argv[++i];
        else if (!strcmp(argv[i], "--frames") && next)    shot_frames = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--coin") && next)      coin_at = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--start") && next)     start_at = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--view") && next) {
            p->view = (enum cr_view)(atoi(argv[++i]) % CR_VIEW_COUNT);
            p->gallery = 1;
        } else {
            fprintf(stderr, "unknown option %s\n", argv[i]);
            return 1;
        }
    }
    if (load_assets(&assets))
        return 1;
    p->assets = &assets;

    cr_settings_default(&p->settings);
    cr_records_default(p->records[0], assets.program);
    cr_records_default(p->records[1], assets.program);
    if (data || !shot)              /* screenshots are reproducible      */
        open_data(p, data);

    if (p->gallery) {
        cr_machine_init(&p->game.m, assets.program);
        p->game.m.ram.v.game_mode = 1;          /* sound on              */
        cr_gallery_build(&p->game.m, p->view);
    } else {
        /* without a window the in-game waits only run the interrupt */
        session_reset(p, shot ? NULL : wait_frame);
    }

    if (shot) {
        if (!p->gallery)
            run_headless(p, shot_frames, coin_at, start_at, autoplay);
        records_sync(p, 1);
        if (menu)
            open_menu(p);
        draw(p);
        return save_shot(shot, p->fb);
    }

    if (open_window(p))
        return 1;
    p->running = 1;

    for (int frames = 1; p->running; frames++) {
        app_frame(p);
        if (smoke && frames >= 300) {
            printf("smoke: %d frames ok, audio device %s\n", frames,
                   p->audio ? "open" : "missing");
            p->running = 0;
        }
    }

    records_sync(p, 1);
    close_window(p);
    return 0;
}
