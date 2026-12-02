/* settings.c -- options and high score table kept on disk. */
#include "cr_frontend.h"
#include "cr_ramdefs.h"
#include "cr_ui.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const struct {
    const char *key;
    size_t      at;
    int         min, max;
} fields[] = {
#define FIELD(name, min, max) {#name, offsetof(cr_settings, name), min, max}
    FIELD(fullscreen, 0, 1), FIELD(integer_scale, 0, 1),
    FIELD(volume, 0, CR_VOLUME_MAX), FIELD(extra, 0, 1), FIELD(lives, 3, 6),
    FIELD(easy_first, 0, 1), FIELD(teleport, 0, 1), FIELD(coinage, 0, 3),
#undef FIELD
};

#define NFIELDS (sizeof fields / sizeof fields[0])

static int *field(const cr_settings *s, size_t i)
{
    return (int *)((char *)s + fields[i].at);
}

void cr_settings_default(cr_settings *s)
{
    s->fullscreen = 0;
    s->integer_scale = 1;
    s->volume = CR_VOLUME_MAX;
    s->extra = 0;
    s->lives = 3;
    s->easy_first = 1;
    s->teleport = 0;
    s->coinage = 1;
}

uint8_t cr_settings_dsw(const cr_settings *s)
{
    return (uint8_t)((s->coinage & 3)
                     | ((s->lives - 3) & 3) << 2
                     | (s->easy_first ? 0x10 : 0)
                     | (s->teleport ? 0 : 0x20));   /* the switch disables */
}

int cr_settings_load(cr_settings *s, const char *path)
{
    char line[128];
    FILE *f = fopen(path, "r");

    if (!f)
        return -1;
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '=');
        char *end;
        long v;

        if (!eq)
            continue;
        *eq = 0;
        v = strtol(eq + 1, &end, 10);
        if (end == eq + 1)
            continue;
        for (size_t i = 0; i < NFIELDS; i++)
            if (!strcmp(line, fields[i].key)
                && v >= fields[i].min && v <= fields[i].max)
                *field(s, i) = (int)v;
    }
    fclose(f);
    return 0;
}

/* Write to a temporary file first, so that a failure keeps the old one. */
static int replace_file(const char *path, const void *data, size_t size)
{
    char tmp[1100];
    FILE *f;
    int ok;

    if (snprintf(tmp, sizeof tmp, "%s.tmp", path) >= (int)sizeof tmp)
        return -1;
    f = fopen(tmp, "wb");
    if (!f)
        return -1;
    ok = fwrite(data, 1, size, f) == size;
    ok = fclose(f) == 0 && ok;
    if (ok) {
        remove(path);               /* rename() does not overwrite here  */
        ok = rename(tmp, path) == 0;
    }
    if (!ok)
        remove(tmp);
    return ok ? 0 : -1;
}

int cr_settings_save(const cr_settings *s, const char *path)
{
    char text[512];
    size_t n = 0;

    for (size_t i = 0; i < NFIELDS; i++)
        n += (size_t)snprintf(text + n, sizeof text - n, "%s=%d\n",
                              fields[i].key, *field(s, i));
    return replace_file(path, text, n);
}

/* ------------------------------------------------------------- high scores  */

static const char magic[4] = {'C', 'R', 'H', '1'};

/* The initials of an entry nobody has taken (immediate bytes at 1DA8). */
static void own_initials(const uint8_t *rom, uint8_t *initials)
{
    initials[0] = rom[0x1db0];
    initials[1] = rom[0x1db3];
    initials[2] = rom[0x1db6];
}

void cr_records_default(uint8_t r[CR_RECORDS_SIZE], const uint8_t *rom)
{
    for (int i = 0; i < CR_RECORDS_SIZE; i += 6) {
        own_initials(rom, r + i);
        memset(r + i + 3, 0, 3);
    }
}

/* Initials are blank (40) or letters, scores packed BCD in falling order. */
int cr_records_valid(const uint8_t r[CR_RECORDS_SIZE])
{
    for (int i = 0; i < CR_RECORDS_SIZE; i += 6) {
        for (int k = 0; k < 3; k++) {
            uint8_t c = r[i + k], d = r[i + 3 + k];
            if (c < 0x40 || c > 0x5a || (d >> 4) > 9 || (d & 15) > 9)
                return 0;
        }
        if (i && memcmp(r + i + 3, r + i - 3, 3) > 0)
            return 0;
    }
    return 1;
}

void cr_records_get(const cr_machine *m, uint8_t r[CR_RECORDS_SIZE])
{
    memcpy(r, &RAM(m, R_HS_TABLE), CR_RECORDS_SIZE);
}

void cr_records_put(cr_machine *m, const uint8_t r[CR_RECORDS_SIZE])
{
    memcpy(&RAM(m, R_HS_TABLE), r, CR_RECORDS_SIZE);
    for (int i = 0; i < CR_RECORDS_SIZE; i += 6)
        if (!(r[i + 3] | r[i + 4] | r[i + 5]))
            own_initials(m->rom, &RAM(m, R_HS_TABLE + i));
    memcpy(&RAM(m, R_HISCORE), r + 3, 3);   /* the score shown on top */
    if (RAM(m, R_ATTRACT) == 1)             /* the table is on screen */
        cr_highscore_draw_table(m);
}

int cr_records_load(uint8_t r[CR_RECORDS_SIZE], const char *path)
{
    uint8_t data[sizeof magic + CR_RECORDS_SIZE + 1];
    FILE *f = fopen(path, "rb");
    size_t n;

    if (!f)
        return -1;
    n = fread(data, 1, sizeof data, f);
    fclose(f);
    if (n != sizeof data - 1 || memcmp(data, magic, sizeof magic)
        || !cr_records_valid(data + sizeof magic))
        return -1;
    memcpy(r, data + sizeof magic, CR_RECORDS_SIZE);
    return 0;
}

int cr_records_save(const uint8_t r[CR_RECORDS_SIZE], const char *path)
{
    uint8_t data[sizeof magic + CR_RECORDS_SIZE];

    memcpy(data, magic, sizeof magic);
    memcpy(data + sizeof magic, r, CR_RECORDS_SIZE);
    return replace_file(path, data, sizeof data);
}
