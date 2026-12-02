/* screenshots.c -- the pictures of the extra mode used by the README, taken
 * from the program as it is now: each scene is a real game set up by hand and
 * drawn by the platform layer. Titles are written in the game's letters.
 *
 * usage: screenshots <assets/gfx.dat> <out_dir>
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cr_assets.h"
#include "cr_frontend.h"
#include "cr_game.h"
#include "cr_platform.h"
#include "cr_power.h"
#include "cr_ramdefs.h"
#include "cr_screen.h"
#include "cr_system.h"
#include "png_write.h"

#define PLAYER   0x4fe4
#define ENEMY    0x4fe8
#define GAP      6
#define TITLE_H  24
#define GREY     0x34343c
#define YELLOW   0xffe000
#define WHITE    0xffffff

static cr_assets assets;
static cr_machine machine;
static uint32_t fb[CR_SCREEN_W * CR_SCREEN_H];
static const char *out_dir;

/* ------------------------------------------------------------------ canvas  */

typedef struct { int w, h; uint8_t *rgb; } canvas;

static canvas new_canvas(int w, int h)
{
    canvas c = {w, h, malloc((size_t)w * h * 3)};

    for (int i = 0; i < w * h; i++) {
        c.rgb[i * 3] = GREY >> 16;
        c.rgb[i * 3 + 1] = (GREY >> 8) & 255;
        c.rgb[i * 3 + 2] = GREY & 255;
    }
    return c;
}

static void plot(canvas *c, int x, int y, uint32_t v)
{
    if (x < 0 || y < 0 || x >= c->w || y >= c->h)
        return;
    c->rgb[(y * c->w + x) * 3] = (uint8_t)(v >> 16);
    c->rgb[(y * c->w + x) * 3 + 1] = (uint8_t)(v >> 8);
    c->rgb[(y * c->w + x) * 3 + 2] = (uint8_t)v;
}

/* Part of the last rendered frame, `k` times its size. */
static void paste(canvas *c, int dx, int dy, int sx, int sy, int w, int h, int k)
{
    for (int y = 0; y < h * k; y++)
        for (int x = 0; x < w * k; x++)
            plot(c, dx + x, dy + y, fb[(sy + y / k) * CR_SCREEN_W + sx + x / k]);
}

/* Capitals, digits and spaces in the game's letters, twice their size. */
static void title(canvas *c, int x, int y, const char *text, uint32_t color)
{
    for (; *text; text++, x += 16) {
        int tile = *text >= '0' && *text <= '9' ? *text - '0' : (uint8_t)*text;

        if (*text == ' ')
            continue;
        for (int j = 0; j < 16; j++)
            for (int i = 0; i < 16; i++)
                if (assets.tiles[tile][(j / 2) * 8 + i / 2])
                    plot(c, x + i, y + j, color);
    }
}

static int save(canvas *c, const char *name)
{
    char path[1024];

    snprintf(path, sizeof path, "%s/%s.png", out_dir, name);
    if (png_write_rgb(path, c->rgb, c->w, c->h)) {
        fprintf(stderr, "cannot write %s\n", path);
        return 1;
    }
    printf("  %s  %d x %d\n", path, c->w, c->h);
    free(c->rgb);
    return 0;
}

/* -------------------------------------------------------------------- game  */

/* One frame of play in which nobody is caught and nothing turns up unasked. */
static void frame(cr_machine *m, uint8_t stick)
{
    m->in0 = (uint8_t)(0xef & ~stick);
    m->in1 = 0x6f;
    m->power.next_frames = 1000;
    cr_interrupt(m);
    cr_main_step(m);
    if (RAM(m, R_MODE) & 0x40) {
        RAM(m, R_MODE) &= (uint8_t)~0x40;
        RAM(m, R_PAUSE) = 0;
        m->ram.v.music_req = 0;
    }
}

static void run(cr_machine *m, uint8_t stick, int frames)
{
    while (frames--)
        frame(m, stick);
}

/* A game of the extra mode with the bottom corridor painted. */
static cr_machine *new_game(void)
{
    cr_machine *m = &machine;

    cr_machine_init(m, assets.program);
    m->extra_boards = 1;
    cr_boot(m);
    for (int f = 0; f < 200; f++) {
        m->in0 = (uint8_t)((f % 20) < 4 && f < 60 ? 0xcf : 0xef);
        m->in1 = 0x6f;
        if (f >= 100 && f < 104)
            m->in1 &= (uint8_t)~0x20;
        cr_interrupt(m);
        cr_main_step(m);
    }
    run(m, 0, 300);
    run(m, 2, 70);
    run(m, 4, 150);
    run(m, 2, 75);
    return m;
}

static void next_level(cr_machine *m)
{
    uint8_t level = RAM(m, R_LEVEL);

    RAM(m, R_MODE) |= 0x20;
    for (int f = 0; f < 3000 && RAM(m, R_LEVEL) == level; f++)
        frame(m, 0);
    run(m, 0, 500);
    run(m, 4, 60);
}

/* Something lies `dx` pixels along the corridor from the player. */
static void lay(cr_machine *m, int kind, int dx)
{
    m->power.item = (uint8_t)kind;
    m->power.item_frames = 500;
    m->power.x = (uint8_t)((RAM(m, PLAYER) + dx) & 0xf8);
    m->power.y = (uint8_t)(RAM(m, PLAYER + 1) & 0xf8);
    m->power.limit = 0;
    m->power.dir = 0;
}

static void shot(canvas *c, int col, const char *name)
{
    int x = col * (CR_SCREEN_W * 2 + GAP * 2);

    cr_video_render(&machine, &assets, fb);
    title(c, x + 8, 4, name, YELLOW);
    paste(c, x, TITLE_H, 0, 0, CR_SCREEN_W, CR_SCREEN_H, 2);
}

static canvas screens(int columns, int rows)
{
    return new_canvas(columns * (CR_SCREEN_W * 2 + GAP * 2) - GAP * 2,
                      rows * (CR_SCREEN_H * 2 + TITLE_H));
}

/* A second row of a sheet: draw into it as if it were the first. */
static canvas row_of(canvas *c, int row)
{
    int at = row * (CR_SCREEN_H * 2 + TITLE_H);
    canvas r = {c->w, c->h - at, c->rgb + (size_t)at * c->w * 3};

    return r;
}

/* The pictures of `kinds` as they lie on painted floor, with their names, at
 * height `y` of the canvas, `per_row` side by side. */
static void legend(canvas *c, int y, const int *kinds, int n, int per_row)
{
    for (int i = 0; i < n; i++) {
        cr_machine *m = new_game();
        int cx = (i % per_row) * (c->w / per_row) + 24;
        int cy = y + (i / per_row) * 112;
        char name[24];

        run(m, 0, 60);
        lay(m, kinds[i], -40);
        cr_video_render(m, &assets, fb);
        paste(c, cx, cy, 240 - m->power.x, 272 - m->power.y, 16, 16, 6);
        m->power.banner_text = (uint8_t)kinds[i];
        m->power.letter = 0;
        cr_power_banner_text(m, name, sizeof name);
        title(c, cx + 112, cy + 40, name, WHITE);
    }
}

static int painted_cells(const cr_machine *m)
{
    int n = 0;

    for (int i = 0x40; i < 0x3a0; i++) {
        int c = m->cram[i] & 0x1f;

        n += c == 2 || c == 4 || c == 6;
    }
    return n;
}

/* Along the way the player is going, set off the bomb where it paints most. */
static void bomb_where_best(void)
{
    static cr_machine walking, trial, best;
    int most = -1;

    walking = machine;
    for (int f = 0; f < 120; f++) {
        frame(&walking, 4);
        trial = walking;
        cr_power_grant(&trial, CR_POWER_BOMB);
        if (painted_cells(&trial) > most) {
            most = painted_cells(&trial);
            best = trial;
        }
    }
    machine = best;
    run(&machine, 0, 30);
}

/* ------------------------------------------------------------------ sheets  */

static int powerups(void)
{
    static const int kinds[] = {
        CR_POWER_TURBO, CR_POWER_FREEZE, CR_POWER_SHIELD, CR_POWER_BOMB,
        CR_POWER_COUNTER, CR_POWER_DECOY, CR_POWER_GLUE, CR_POWER_LETTER,
        CR_POWER_PRIZE,
    };
    canvas c = new_canvas(3 * (CR_SCREEN_W * 2 + GAP * 2) - GAP * 2,
                          CR_SCREEN_H * 2 + TITLE_H + 3 * 112 + 16);
    cr_machine *m;

    m = new_game();
    cr_power_grant(m, CR_POWER_TURBO);
    run(m, 2, 55);
    lay(m, CR_POWER_SHIELD, -40);
    shot(&c, 0, "TURBO");

    m = new_game();
    cr_power_grant(m, CR_POWER_SHIELD);
    cr_power_grant(m, CR_POWER_FREEZE);
    run(m, 2, 55);
    shot(&c, 1, "SHIELD AND ICE");

    new_game();
    bomb_where_best();
    shot(&c, 2, "PAINT BOMB");

    legend(&c, CR_SCREEN_H * 2 + TITLE_H + 16, kinds, 9, 3);
    return save(&c, "powerups");
}

static int bonuses(void)
{
    canvas c = screens(3, 2), second;
    cr_machine *m;

    m = new_game();
    cr_power_grant(m, CR_POWER_COUNTER);
    run(m, 2, 55);
    RAM(m, ENEMY) = (uint8_t)(RAM(m, PLAYER) + 0x18);
    RAM(m, ENEMY + 1) = RAM(m, PLAYER + 1);
    cr_power_touch(m, ENEMY);
    lay(m, CR_POWER_COUNTER, -40);
    run(m, 0, 2);
    RAM(m, ENEMY + 2) = (uint8_t)(RAM(m, PLAYER) - 0x48);   /* frightened */
    RAM(m, ENEMY + 3) = RAM(m, PLAYER + 1);
    run(m, 0, 2);
    shot(&c, 0, "COUNTER ATTACK");

    m = new_game();
    cr_power_grant(m, CR_POWER_GLUE);
    run(m, 4, 55);
    lay(m, CR_POWER_PRIZE, 32);
    run(m, 0, 2);
    m->power.combo_cells = CR_COMBO_X3;
    m->power.combo_idle = 0;
    shot(&c, 1, "PRIZE COMBO GLUE");

    m = new_game();
    m->power.letters[0] = 3;
    cr_power_grant(m, CR_POWER_DECOY);
    cr_power_grant(m, CR_POWER_OIL);
    run(m, 2, 70);
    lay(m, CR_POWER_OIL, 40);
    shot(&c, 2, "DECOY AND OIL");

    second = row_of(&c, 1);
    m = new_game();
    m->power.letters[0] = 15;
    m->power.letter = 4;
    lay(m, CR_POWER_LETTER, -40);
    shot(&second, 0, "THE LAST LETTER");

    m = new_game();
    m->power.letters[0] = 15;
    m->power.letter = 4;
    cr_power_grant(m, CR_POWER_LETTER);
    run(m, 0, 60);
    shot(&second, 1, "EXTRA LIFE");

    return save(&c, "bonuses_ingame");
}

static int traps(void)
{
    static const int kinds[] = {
        CR_POWER_OIL, CR_POWER_DOUBLES, CR_POWER_REVERSE, CR_POWER_DRY,
        CR_POWER_BLACKOUT,
    };
    canvas c = new_canvas(3 * (CR_SCREEN_W * 2 + GAP * 2) - GAP * 2,
                          CR_SCREEN_H * 2 + TITLE_H + 40 + 2 * 112);
    cr_machine *m;

    m = new_game();
    cr_power_grant(m, CR_POWER_DOUBLES);
    run(m, 0, 75);
    shot(&c, 0, "DOUBLE TROUBLE");

    m = new_game();
    cr_power_grant(m, CR_POWER_BLACKOUT);
    run(m, 2, 55);
    shot(&c, 1, "BLACKOUT");

    m = new_game();
    m->power.letters[0] = 7;
    cr_power_grant(m, CR_POWER_REVERSE);
    cr_power_grant(m, CR_POWER_DRY);
    run(m, 0, 55);
    lay(m, CR_POWER_DOUBLES, -40);
    shot(&c, 2, "REVERSE AND DRY");

    title(&c, 8, CR_SCREEN_H * 2 + TITLE_H + 12, "TRAPS ARE ALWAYS BLACK",
          YELLOW);
    legend(&c, CR_SCREEN_H * 2 + TITLE_H + 44, kinds, 5, 3);
    return save(&c, "traps_ingame");
}

static void status(cr_machine *m, int finished, int lives, int letters)
{
    RAM(m, R_LEVEL_ICONS) = (uint8_t)finished;
    cr_draw_level_icons(m);
    RAM(m, R_P1_LIVES) = (uint8_t)lives;
    cr_draw_lives(m);
    m->power.letters[0] = (uint8_t)letters;
}

static int paint_bottom(void)
{
    canvas c = screens(3, 1);
    cr_machine *m;

    m = new_game();
    status(m, 0, 5, 0);
    run(m, 0, 2);
    shot(&c, 0, "LEVEL 1");

    m = new_game();
    next_level(m);
    cr_power_grant(m, CR_POWER_TURBO);
    cr_power_grant(m, CR_POWER_SHIELD);
    run(m, 0, 100);
    status(m, 1, 3, 7);
    shot(&c, 1, "LEVEL 2 WITH EFFECTS");

    m = new_game();
    for (int i = 0; i < 5; i++)
        next_level(m);
    cr_power_grant(m, CR_POWER_TURBO);
    cr_power_grant(m, CR_POWER_SHIELD);
    run(m, 0, 100);
    status(m, 5, 5, 15);
    shot(&c, 2, "LEVEL 6 MANY LIVES");

    return save(&c, "paint_bottom");
}

static int level_number(void)
{
    static const struct { int finished, letters; const char *name; } part[] = {
        {1, 0, "1 LEVEL FINISHED"},
        {12, 7, "12 WITH EFFECTS"},
        {255, 15, "255 THE MOST"},
    };
    const int top = CR_SCREEN_H - 24;
    canvas c = new_canvas(3 * (CR_SCREEN_W * 2 + GAP * 2) - GAP * 2,
                          TITLE_H + 24 * 2);

    for (int i = 0; i < 3; i++) {
        cr_machine *m = new_game();
        int x = i * (CR_SCREEN_W * 2 + GAP * 2);

        if (i) {
            cr_power_grant(m, CR_POWER_TURBO);
            cr_power_grant(m, CR_POWER_SHIELD);
            run(m, 0, 100);
        }
        status(m, part[i].finished, 5, part[i].letters);
        cr_video_render(m, &assets, fb);
        title(&c, x + 8, 4, part[i].name, YELLOW);
        paste(&c, x, TITLE_H, 0, top, CR_SCREEN_W, 24, 2);
    }
    return save(&c, "level_number");
}

static int extra_mode(void)
{
    static const char *const names[] = {
        "ORIGINAL", "CROSSROADS", "BATTLEMENTS", "ZIGZAG",
    };
    canvas c = screens(4, 1);
    cr_machine *m = new_game();

    for (int i = 0; i < 4; i++) {
        if (i)
            next_level(m);
        shot(&c, i, names[i]);
    }
    return save(&c, "extra_mode");
}

int main(int argc, char **argv)
{
    if (cr_assets_load(&assets, argc > 1 ? argv[1] : "assets/gfx.dat"))
        return 1;
    out_dir = argc > 2 ? argv[2] : "assets";
    return powerups() || bonuses() || traps() || paint_bottom()
           || level_number() || extra_mode();
}
