/* cr_ui.h -- what a PC front-end adds around the game: settings, saved high
 * scores, a four way stick and an options menu. No dependency on SDL. */
#ifndef CR_UI_H
#define CR_UI_H

#include <stdint.h>
#include "cr_assets.h"
#include "cr_machine.h"

/* ---------------------------------------------------------------- settings  */

#define CR_VOLUME_MAX 10

typedef struct {
    /* presentation: applied at once */
    int fullscreen;         /* 0 or 1                                    */
    int integer_scale;      /* 0 or 1                                    */
    int volume;             /* 0..CR_VOLUME_MAX                          */
    /* the game: applied when it is reset */
    int extra;              /* 0 classic, 1 extra boards                 */
    /* the board's switches */
    int lives;              /* 3..6                                      */
    int easy_first;         /* first board easy                          */
    int teleport;           /* teleport holes                            */
    int coinage;            /* 0 free play, 1: 1 coin 1 credit,
                               2: 1 coin 2 credits, 3: 2 coins 1 credit  */
} cr_settings;

void    cr_settings_default(cr_settings *s);
/* Text file of "key=value" lines. Unknown or out of range entries are ignored.
 * Both return 0 on success. */
int     cr_settings_load(cr_settings *s, const char *path);
int     cr_settings_save(const cr_settings *s, const char *path);
/* The value of the DSW1 switches. */
uint8_t cr_settings_dsw(const cr_settings *s);

/* ------------------------------------------------------------- high scores  */

#define CR_RECORDS_SIZE 30          /* 5 entries: 3 initials, 3 BCD score */

/* The table as the program `rom` starts it. */
void cr_records_default(uint8_t r[CR_RECORDS_SIZE], const uint8_t *rom);
int  cr_records_valid(const uint8_t r[CR_RECORDS_SIZE]);
void cr_records_get(const cr_machine *m, uint8_t r[CR_RECORDS_SIZE]);
/* Put a table into a machine that has already run cr_boot(). Entries with no
 * score take the program's initials. */
void cr_records_put(cr_machine *m, const uint8_t r[CR_RECORDS_SIZE]);
int  cr_records_load(uint8_t r[CR_RECORDS_SIZE], const char *path);
int  cr_records_save(const uint8_t r[CR_RECORDS_SIZE], const char *path);

/* ---------------------------------------------------------------- joystick  */

/* The cabinet has a four way stick: report one direction at a time, the one
 * pressed most recently. Directions are the bits of IN0 (1 up, 2 left,
 * 4 right, 8 down), here set while pressed. */
typedef struct {
    uint8_t order[4];       /* held directions, oldest first             */
    int     count;
} cr_stick;

uint8_t cr_stick_filter(cr_stick *s, uint8_t pressed);

/* -------------------------------------------------------------------- text  */

/* Draw with the game's own letters (A-Z, 0-9 and space) over a rendered frame.
 * `col` and `row` count 8x8 cells. */
void cr_text_draw(const cr_assets *a, uint32_t *fb, int col, int row,
                  const char *text, uint32_t color);
void cr_text_dim(uint32_t *fb);
void cr_text_box(uint32_t *fb, int col, int row, int cols, int rows);

/* -------------------------------------------------------------------- menu  */

enum cr_menu_item {
    CR_MENU_CONTINUE, CR_MENU_FULLSCREEN, CR_MENU_SCALE, CR_MENU_VOLUME,
    CR_MENU_MODE, CR_MENU_LIVES, CR_MENU_FIRST, CR_MENU_TELEPORT,
    CR_MENU_COINAGE,
    CR_MENU_RESET, CR_MENU_ERASE, CR_MENU_QUIT, CR_MENU_ITEMS
};

enum cr_menu_key {
    CR_KEY_UP, CR_KEY_DOWN, CR_KEY_LEFT, CR_KEY_RIGHT, CR_KEY_ACCEPT,
    CR_KEY_BACK
};

/* What the front-end has to do after a key. */
enum cr_menu_event {
    CR_EVENT_NONE, CR_EVENT_CHANGED, CR_EVENT_CLOSE, CR_EVENT_RESET,
    CR_EVENT_ERASE, CR_EVENT_QUIT
};

typedef struct {
    int item;
    int confirm;            /* waiting for a second ACCEPT               */
} cr_menu;

void cr_menu_open(cr_menu *menu);
enum cr_menu_event cr_menu_press(cr_menu *menu, cr_settings *s,
                                 enum cr_menu_key key);
/* `pending`: the game is running with other options than these. */
void cr_menu_draw(const cr_menu *menu, const cr_settings *s, int pending,
                  const cr_assets *a, uint32_t *fb);

#endif
