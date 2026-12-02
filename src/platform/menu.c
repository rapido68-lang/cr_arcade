/* menu.c -- the options menu, the on screen text and the four way stick. */
#include "cr_platform.h"
#include "cr_ui.h"

#include <stdio.h>
#include <string.h>

#define WHITE  0xffffffffu
#define YELLOW 0xffffe000u
#define GREY   0xff9090b0u
#define RED    0xffff4040u

/* ---------------------------------------------------------------- joystick  */

uint8_t cr_stick_filter(cr_stick *s, uint8_t pressed)
{
    int n = 0;
    uint8_t known = 0;

    for (int i = 0; i < s->count; i++)          /* forget released ones  */
        if (pressed & s->order[i]) {
            s->order[n++] = s->order[i];
            known |= s->order[i];
        }
    for (uint8_t bit = 1; bit < 0x10; bit <<= 1)
        if ((pressed & bit) && !(known & bit))
            s->order[n++] = bit;
    s->count = n;
    return n ? s->order[n - 1] : 0;
}

/* -------------------------------------------------------------------- text  */

static int glyph(char c)
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if (c >= 'A' && c <= 'Z')
        return c;
    return 0x40;                                /* blank                 */
}

void cr_text_draw(const cr_assets *a, uint32_t *fb, int col, int row,
                  const char *text, uint32_t color)
{
    for (; *text; text++, col++) {
        const uint8_t *pix = a->tiles[glyph(*text)];

        if (col < 0 || col >= CR_SCREEN_W / 8 || row < 0
            || row >= CR_SCREEN_H / 8)
            continue;
        for (int y = 0; y < 8; y++)
            for (int x = 0; x < 8; x++)
                if (pix[y * 8 + x])
                    fb[(row * 8 + y) * CR_SCREEN_W + col * 8 + x] = color;
    }
}

void cr_text_dim(uint32_t *fb)
{
    for (int i = 0; i < CR_SCREEN_W * CR_SCREEN_H; i++)
        fb[i] = 0xff000000u | ((fb[i] >> 3) & 0x001f1f1fu);
}

void cr_text_box(uint32_t *fb, int col, int row, int cols, int rows)
{
    for (int y = row * 8; y < (row + rows) * 8; y++)
        for (int x = col * 8; x < (col + cols) * 8; x++)
            if (x >= 0 && x < CR_SCREEN_W && y >= 0 && y < CR_SCREEN_H)
                fb[y * CR_SCREEN_W + x] = 0xff000000u;
}

/* -------------------------------------------------------------------- menu  */

static const char *const labels[CR_MENU_ITEMS] = {
    "CONTINUE", "SCREEN", "SCALING", "VOLUME", "MODE", "LIVES",
    "FIRST LEVEL", "TELEPORT HOLES", "COINAGE", "RESET GAME",
    "ERASE HIGH SCORES", "QUIT"
};

static const int rows[CR_MENU_ITEMS] = {
    6, 8, 10, 12, 15, 17, 19, 21, 23, 25, 27, 29
};

void cr_menu_open(cr_menu *menu)
{
    menu->item = CR_MENU_CONTINUE;
    menu->confirm = 0;
}

/* Move a value by one step, wrapping around. */
static int step(int v, int dir, int min, int max)
{
    v += dir;
    return v > max ? min : v < min ? max : v;
}

static enum cr_menu_event change(const cr_menu *menu, cr_settings *s, int dir)
{
    switch (menu->item) {
    case CR_MENU_FULLSCREEN: s->fullscreen = !s->fullscreen;            break;
    case CR_MENU_SCALE:      s->integer_scale = !s->integer_scale;      break;
    case CR_MENU_VOLUME: {                      /* does not wrap around  */
        int v = s->volume + dir;
        if (v < 0 || v > CR_VOLUME_MAX)
            return CR_EVENT_NONE;
        s->volume = v;
        break;
    }
    case CR_MENU_MODE:       s->extra = !s->extra;                      break;
    case CR_MENU_LIVES:      s->lives = step(s->lives, dir, 3, 6);      break;
    case CR_MENU_FIRST:      s->easy_first = !s->easy_first;            break;
    case CR_MENU_TELEPORT:   s->teleport = !s->teleport;                break;
    case CR_MENU_COINAGE:    s->coinage = step(s->coinage, dir, 0, 3);  break;
    default:                 return CR_EVENT_NONE;
    }
    return CR_EVENT_CHANGED;
}

enum cr_menu_event cr_menu_press(cr_menu *menu, cr_settings *s,
                                 enum cr_menu_key key)
{
    switch (key) {
    case CR_KEY_UP:
    case CR_KEY_DOWN:
        menu->item = step(menu->item, key == CR_KEY_UP ? -1 : 1,
                          0, CR_MENU_ITEMS - 1);
        menu->confirm = 0;
        return CR_EVENT_NONE;
    case CR_KEY_LEFT:
        return change(menu, s, -1);
    case CR_KEY_RIGHT:
        return change(menu, s, 1);
    case CR_KEY_BACK:
        if (menu->confirm) {
            menu->confirm = 0;
            return CR_EVENT_NONE;
        }
        return CR_EVENT_CLOSE;
    case CR_KEY_ACCEPT:
        break;
    }
    switch (menu->item) {
    case CR_MENU_CONTINUE:
        return CR_EVENT_CLOSE;
    case CR_MENU_QUIT:
        return CR_EVENT_QUIT;
    case CR_MENU_RESET:
    case CR_MENU_ERASE:                         /* these lose something  */
        if (!menu->confirm) {
            menu->confirm = 1;
            return CR_EVENT_NONE;
        }
        menu->confirm = 0;
        return menu->item == CR_MENU_RESET ? CR_EVENT_RESET : CR_EVENT_ERASE;
    case CR_MENU_VOLUME:
        return CR_EVENT_NONE;
    default:
        return change(menu, s, 1);
    }
}

static void value_text(int item, const cr_settings *s, char *out, size_t size)
{
    static const char *const coinage[4] = {
        "FREE PLAY", "1 COIN 1 PLAY", "1 COIN 2 PLAYS", "2 COINS 1 PLAY"
    };

    out[0] = 0;
    switch (item) {
    case CR_MENU_FULLSCREEN:
        snprintf(out, size, "%s", s->fullscreen ? "FULL" : "WINDOW");
        break;
    case CR_MENU_SCALE:
        snprintf(out, size, "%s", s->integer_scale ? "INTEGER" : "FIT");
        break;
    case CR_MENU_VOLUME:   snprintf(out, size, "%d", s->volume);       break;
    case CR_MENU_MODE:
        snprintf(out, size, "%s", s->extra ? "EXTRA" : "CLASSIC");
        break;
    case CR_MENU_LIVES:    snprintf(out, size, "%d", s->lives);        break;
    case CR_MENU_FIRST:
        snprintf(out, size, "%s", s->easy_first ? "EASY" : "HARD");
        break;
    case CR_MENU_TELEPORT:
        snprintf(out, size, "%s", s->teleport ? "ON" : "OFF");
        break;
    case CR_MENU_COINAGE:
        snprintf(out, size, "%s", coinage[s->coinage & 3]);
        break;
    }
}

static void centred(const cr_assets *a, uint32_t *fb, int row,
                    const char *text, uint32_t color)
{
    int col = (CR_SCREEN_W / 8 - (int)strlen(text)) / 2;

    cr_text_draw(a, fb, col, row, text, color);
}

void cr_menu_draw(const cr_menu *menu, const cr_settings *s, int pending,
                  const cr_assets *a, uint32_t *fb)
{
    cr_text_dim(fb);
    cr_text_box(fb, 1, 2, 26, 32);
    centred(a, fb, 3, "OPTIONS", RED);

    for (int i = 0; i < CR_MENU_ITEMS; i++) {
        uint32_t color = i == menu->item ? YELLOW : WHITE;
        char value[16];

        value_text(i, s, value, sizeof value);
        if (value[0]) {
            cr_text_draw(a, fb, 2, rows[i], labels[i], color);
            cr_text_draw(a, fb, 26 - (int)strlen(value), rows[i], value, color);
        } else {
            centred(a, fb, rows[i],
                    i == menu->item && menu->confirm ? "PRESS AGAIN"
                                                     : labels[i], color);
        }
    }
    if (pending) {
        centred(a, fb, 31, "RESET THE GAME TO", RED);
        centred(a, fb, 32, "APPLY THE CHANGES", RED);
    } else {
        centred(a, fb, 31, "ARROWS TO CHOOSE", GREY);
        centred(a, fb, 32, "ENTER TO ACCEPT", GREY);
    }
}
