/* ui_test.c -- settings, saved high scores, four way stick and menu. These
 * have no counterpart in the original, so they are checked on their own.
 * Files are written next to the build products. */
#include <stdio.h>
#include <string.h>

#include "cr_game.h"
#include "cr_ramdefs.h"
#include "cr_system.h"
#include "cr_ui.h"
#include "ui_test.h"

#define INI "build/test_settings.ini"
#define DAT "build/test_records.dat"

#define CHECK(c)                                                           \
    do {                                                                   \
        if (!(c)) {                                                        \
            printf("FAIL ui_test.c:%d: %s\n", __LINE__, #c);               \
            return 1;                                                      \
        }                                                                  \
    } while (0)

static void put_text(const char *path, const char *text, size_t n)
{
    FILE *f = fopen(path, "wb");

    if (f) {
        fwrite(text, 1, n, f);
        fclose(f);
    }
}

static int test_settings(void)
{
    cr_settings a, b;

    cr_settings_default(&a);
    CHECK(cr_settings_dsw(&a) == 0x31);         /* the machine's default */
    a.lives = 6, a.teleport = 1, a.easy_first = 0, a.coinage = 3;
    a.volume = 4, a.fullscreen = 1, a.integer_scale = 0, a.extra = 1;
    CHECK(cr_settings_dsw(&a) == 0x0f);
    CHECK(cr_settings_save(&a, INI) == 0);
    CHECK(cr_settings_save(&a, INI) == 0);      /* over an existing file */
    cr_settings_default(&b);
    CHECK(cr_settings_load(&b, INI) == 0);
    CHECK(!memcmp(&a, &b, sizeof a));

    static const char bad[] =
        "lives=9\nvolume=-1\ncoinage=x\nnothing=1\njunk\nteleport=1\n";
    put_text(INI, bad, sizeof bad - 1);
    cr_settings_default(&b);
    CHECK(cr_settings_load(&b, INI) == 0);
    CHECK(b.lives == 3 && b.volume == CR_VOLUME_MAX && b.coinage == 1);
    CHECK(b.teleport == 1);
    remove(INI);
    CHECK(cr_settings_load(&b, INI) != 0);
    printf("ok   settings file\n");
    return 0;
}

/* Run the game from power on until `frames` have passed. */
static void run(cr_machine *m, int frames)
{
    while (frames--) {
        cr_interrupt(m);
        cr_main_step(m);
    }
}

static int test_records(const uint8_t *rom)
{
    uint8_t table[CR_RECORDS_SIZE] = {
        'A', 'N', 'A', 0x12, 0x34, 0x50,  'B', 'O', 0x40, 0x01, 0x00, 0x00,
    };
    uint8_t r[CR_RECORDS_SIZE], bad[CR_RECORDS_SIZE];
    static cr_machine m, fresh;

    cr_records_default(r, rom);
    memcpy(table + 12, r + 12, CR_RECORDS_SIZE - 12);   /* empty entries */
    CHECK(cr_records_valid(r) && cr_records_valid(table));
    memcpy(bad, table, sizeof bad);
    bad[0] = 0x20;
    CHECK(!cr_records_valid(bad));              /* not a letter          */
    memcpy(bad, table, sizeof bad);
    bad[3] = 0x1a;
    CHECK(!cr_records_valid(bad));              /* not BCD               */
    memcpy(bad, table, sizeof bad);
    bad[9] = 0x99;
    CHECK(!cr_records_valid(bad));              /* out of order          */

    CHECK(cr_records_save(table, DAT) == 0);
    CHECK(cr_records_load(r, DAT) == 0 && !memcmp(r, table, sizeof r));
    put_text(DAT, "CRH1short", 9);
    CHECK(cr_records_load(r, DAT) != 0);
    CHECK(!memcmp(r, table, sizeof r));         /* left as it was        */
    remove(DAT);

    /* the default table is the one the game starts with */
    cr_machine_init(&fresh, rom);
    cr_boot(&fresh);
    cr_records_default(r, rom);
    cr_records_get(&fresh, bad);
    CHECK(!memcmp(r, bad, sizeof r));

    /* empty entries saved with other initials take the program's own */
    memcpy(bad, table, sizeof bad);
    memcpy(bad + 12, "XYZ", 3);
    cr_records_put(&fresh, bad);
    cr_records_get(&fresh, r);
    CHECK(!memcmp(r, table, sizeof r));

    /* a restored table reaches the screen and stays through the demo */
    cr_machine_init(&m, rom);
    cr_boot(&m);
    cr_records_put(&m, table);
    CHECK(m.vram[0x2cb - 0x40] == 'A');         /* first initial shown   */
    run(&m, 1);
    CHECK(m.vram[0x3f3 - 1] != 0x40);           /* top score printed     */
    run(&m, 20000);
    cr_records_get(&m, r);
    CHECK(!memcmp(r, table, sizeof r));
    CHECK(!memcmp(&RAM(&m, R_HISCORE), table + 3, 3));
    printf("ok   high score table kept and restored\n");
    return 0;
}

/* Play many games with random controls: the table must always be something that
 * can be saved and loaded again. */
static int test_records_play(const uint8_t *rom)
{
    static cr_machine m;
    uint32_t x = 12345;
    uint8_t r[CR_RECORDS_SIZE], last[CR_RECORDS_SIZE];
    int changes = 0, settled = 0, unsettled = 0;
    uint8_t stick = 0xef;

    cr_machine_init(&m, rom);
    cr_boot(&m);
    cr_records_get(&m, last);
    for (long f = 0; f < 600000; f++) {
        if (f % 16 == 0) {
            x ^= x << 13, x ^= x >> 17, x ^= x << 5;
            stick = (uint8_t)(0xef & ~(1u << (x % 4)));
        }
        m.in0 = stick;
        m.in1 = 0x6f;
        if (!(RAM(&m, R_MODE) & 3)) {
            if (f % 600 < 4)
                m.in0 &= (uint8_t)~0x20;        /* coin                  */
            if (f % 600 >= 300 && f % 600 < 304)
                m.in1 &= (uint8_t)~0x20;        /* start                 */
        }
        cr_interrupt(&m);
        cr_main_step(&m);
        cr_records_get(&m, r);
        CHECK(cr_records_valid(r));
        if (memcmp(r, last, sizeof r)) {
            memcpy(last, r, sizeof r);
            changes++;
            unsettled = 1;
        }
        /* the front-end saves once the initials entry is over */
        if (unsettled && RAM(&m, R_ENTRY) == 0) {
            settled++;
            unsettled = 0;
        }
        CHECK(!m.fault);
    }
    CHECK(changes > 0 && settled > 0);
    printf("ok   table valid through random games (%d changes, saved %d times)\n",
           changes, settled);
    return 0;
}

static int test_stick(void)
{
    cr_stick s = {{0}, 0};

    CHECK(cr_stick_filter(&s, 0) == 0);
    CHECK(cr_stick_filter(&s, 4) == 4);
    CHECK(cr_stick_filter(&s, 4 | 1) == 1);     /* newest wins           */
    CHECK(cr_stick_filter(&s, 4 | 1) == 1);
    CHECK(cr_stick_filter(&s, 4) == 4);         /* back to the held one  */
    CHECK(cr_stick_filter(&s, 4 | 2 | 8) == 8);
    CHECK(cr_stick_filter(&s, 4 | 2) == 2);
    CHECK(cr_stick_filter(&s, 0) == 0);
    CHECK(cr_stick_filter(&s, 15) == 8 && s.count == 4);
    printf("ok   four way stick\n");
    return 0;
}

static int test_menu(void)
{
    cr_menu menu;
    cr_settings s;

    cr_settings_default(&s);
    cr_menu_open(&menu);
    CHECK(cr_menu_press(&menu, &s, CR_KEY_ACCEPT) == CR_EVENT_CLOSE);
    CHECK(cr_menu_press(&menu, &s, CR_KEY_BACK) == CR_EVENT_CLOSE);
    CHECK(cr_menu_press(&menu, &s, CR_KEY_UP) == CR_EVENT_NONE);
    CHECK(menu.item == CR_MENU_QUIT);           /* wraps                 */
    CHECK(cr_menu_press(&menu, &s, CR_KEY_ACCEPT) == CR_EVENT_QUIT);

    menu.item = CR_MENU_ERASE;                  /* asks twice            */
    CHECK(cr_menu_press(&menu, &s, CR_KEY_ACCEPT) == CR_EVENT_NONE);
    CHECK(cr_menu_press(&menu, &s, CR_KEY_BACK) == CR_EVENT_NONE);
    CHECK(cr_menu_press(&menu, &s, CR_KEY_ACCEPT) == CR_EVENT_NONE);
    CHECK(cr_menu_press(&menu, &s, CR_KEY_ACCEPT) == CR_EVENT_ERASE);
    CHECK(cr_menu_press(&menu, &s, CR_KEY_ACCEPT) == CR_EVENT_NONE);
    cr_menu_press(&menu, &s, CR_KEY_UP);        /* moving away cancels   */
    cr_menu_press(&menu, &s, CR_KEY_DOWN);
    CHECK(cr_menu_press(&menu, &s, CR_KEY_ACCEPT) == CR_EVENT_NONE);

    menu.item = CR_MENU_VOLUME;
    CHECK(cr_menu_press(&menu, &s, CR_KEY_RIGHT) == CR_EVENT_NONE);
    for (int i = 0; i < CR_VOLUME_MAX; i++)
        CHECK(cr_menu_press(&menu, &s, CR_KEY_LEFT) == CR_EVENT_CHANGED);
    CHECK(s.volume == 0);
    CHECK(cr_menu_press(&menu, &s, CR_KEY_LEFT) == CR_EVENT_NONE);

    menu.item = CR_MENU_MODE;
    CHECK(cr_menu_press(&menu, &s, CR_KEY_ACCEPT) == CR_EVENT_CHANGED);
    CHECK(s.extra == 1 && cr_settings_dsw(&s) == 0x31);

    menu.item = CR_MENU_LIVES;
    CHECK(cr_menu_press(&menu, &s, CR_KEY_LEFT) == CR_EVENT_CHANGED);
    CHECK(s.lives == 6);
    CHECK(cr_menu_press(&menu, &s, CR_KEY_ACCEPT) == CR_EVENT_CHANGED);
    CHECK(s.lives == 3);
    menu.item = CR_MENU_COINAGE;
    for (int i = 0; i < 4; i++)
        cr_menu_press(&menu, &s, CR_KEY_RIGHT);
    CHECK(s.coinage == 1);
    printf("ok   options menu\n");
    return 0;
}

int test_ui(const uint8_t *rom)
{
    return test_settings() || test_records(rom) || test_records_play(rom)
           || test_stick() || test_menu();
}
