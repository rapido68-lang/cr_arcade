/* extract_assets.c -- Crush Roller (bootleg "crushbl") asset extractor.
 *
 * Verifies the ROM set by CRC32, decodes tiles, sprites, palette, colour table
 * and sound waveforms into assets/gfx.dat, and writes PNG preview sheets.
 * The gfx layout is the Pac-Man board layout (MAME gfx_layout).
 *
 * Usage:  extract_assets <roms_dir> <out_dir> [original_set_dir]
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "png_write.h"
#include "crc32.h"

static uint8_t *load_rom(const char *dir, const char *name, size_t want, uint32_t crc)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "ERROR: cannot open %s\n", path); exit(1); }
    uint8_t *buf = malloc(want + 1);
    size_t got = fread(buf, 1, want + 1, f);
    fclose(f);
    if (got != want || crc32_buf(buf, want) != crc) {
        fprintf(stderr, "ERROR: %s: wrong size or CRC (want %zu bytes, %08x)\n",
                name, want, (unsigned)crc);
        exit(1);
    }
    printf("  ok  %-14s %zu bytes  crc %08x\n", name, want, (unsigned)crc);
    return buf;
}

/* --------------------------------------------------------------- gfx decode */

static int getbit(const uint8_t *d, int bitpos)
{ return (d[bitpos >> 3] >> (7 - (bitpos & 7))) & 1; }

/* A pixel is two bits, four apart in the ROM. The first one is the high bit:
 * swapping them exchanges colours 1 and 2 of every tile and sprite. */
static int getpen(const uint8_t *d, int bitpos)
{ return (getbit(d, bitpos) << 1) | getbit(d, bitpos + 4); }

/* tile: 8x8, out[64] pen indices 0..3 */
static void decode_tile(const uint8_t *src, uint8_t *out)
{
    static const int xo[8] = {64,65,66,67, 0,1,2,3};
    static const int yo[8] = {0,8,16,24,32,40,48,56};
    for (int y = 0; y < 8; y++)
        for (int x = 0; x < 8; x++) {
            out[y*8+x] = (uint8_t)getpen(src, xo[x] + yo[y]);
        }
}
/* sprite: 16x16, out[256] pen indices 0..3 */
static void decode_sprite(const uint8_t *src, uint8_t *out)
{
    static const int xo[16] = {64,65,66,67, 128,129,130,131, 192,193,194,195, 0,1,2,3};
    static const int yo[16] = {0,8,16,24,32,40,48,56, 256,264,272,280,288,296,304,312};
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++) {
            out[y*16+x] = (uint8_t)getpen(src, xo[x] + yo[y]);
        }
}

/* ------------------------------------------------------------------- colors */

typedef struct { uint8_t r, g, b; } RGB;

static void decode_palette(const uint8_t *prom, RGB pal[16])
{
    for (int i = 0; i < 16; i++) {
        int c = prom[i];
        int r = 0x21*((c>>0)&1) + 0x47*((c>>1)&1) + 0x97*((c>>2)&1);
        int g = 0x21*((c>>3)&1) + 0x47*((c>>4)&1) + 0x97*((c>>5)&1);
        int b = 0x51*((c>>6)&1) + 0xae*((c>>7)&1);
        pal[i].r = r>255?255:r; pal[i].g = g>255?255:g; pal[i].b = b>255?255:b;
    }
}


/* Rotate an NxN pen bitmap into upright (portrait monitor) orientation. */
static void rotate(uint8_t *px, int n)
{
    uint8_t tmp[256];
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++)
            tmp[y*n+x] = px[(n-1-x)*n + y];
    memcpy(px, tmp, (size_t)n * n);
}

/* Preview sheet of `count` NxN bitmaps, 16 per row, colour code `cc`. */
static void sheet(const char *out, const char *name, const uint8_t *gfx, int n,
                  int count, const RGB *pal, const uint8_t *clut, int cc)
{
    enum { COLS = 16, ZOOM = 3, GAP = 2 };
    int cell = n * ZOOM + GAP, rows = (count + COLS - 1) / COLS;
    int w = COLS * cell + GAP, h = rows * cell + GAP;
    uint8_t *rgb = malloc((size_t)w * h * 3);
    memset(rgb, 60, (size_t)w * h * 3);
    for (int i = 0; i < count; i++)
        for (int y = 0; y < n * ZOOM; y++)
            for (int x = 0; x < n * ZOOM; x++) {
                int pen = gfx[i*n*n + (y/ZOOM)*n + x/ZOOM];
                RGB c = pal[clut[(cc*4 + pen) & 0xff] & 0x0f];
                int px = GAP + (i % COLS) * cell + x, py = GAP + (i / COLS) * cell + y;
                memcpy(rgb + ((size_t)py * w + px) * 3, &c, 3);
            }
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", out, name);
    if (png_write_rgb(path, rgb, w, h)) { fprintf(stderr, "ERROR: cannot write %s\n", path); exit(1); }
    printf("  wrote %s (%dx%d)\n", path, w, h);
    free(rgb);
}

/* The set the port is made from is a bootleg that blanked the authors' credits.
 * If the original program (set "crush", Kural) is at hand, put back just the
 * bytes of the credits: the copyright line, the sign and year next to it, and
 * the initials of the empty high score table. Its protection is left out. */
static void restore_credits(const char *dir, uint8_t *program)
{
    static const struct { const char *name; uint32_t crc; uint16_t base; }
        part[2] = {
            {"crushkrl.6e", 0xa8dd8f54, 0x0000},
            {"crushkrl.6f", 0x91387299, 0x1000},
        };
    static const struct { uint16_t from, to; } range[] = {
        {0x0d08, 0x0d1f},                       /* the company's name    */
        {0x0d2d, 0x0d2d}, {0x0d30, 0x0d30},     /* where the sign goes   */
        {0x0d35, 0x0d35}, {0x0d38, 0x0d38},     /* ...and its look       */
        {0x0d3f, 0x0d42},                       /* the year              */
        {0x1db0, 0x1db0}, {0x1db3, 0x1db3},     /* initials              */
        {0x1db6, 0x1db6},
    };
    char path[1024];

    for (int i = 0; i < 2; i++) {
        snprintf(path, sizeof path, "%s/%s", dir, part[i].name);
        FILE *f = fopen(path, "rb");
        if (!f) {
            printf("  no %s: the credits stay blank, as in the bootleg\n",
                   path);
            return;
        }
        fclose(f);
    }
    for (int i = 0; i < 2; i++) {
        uint8_t *p = load_rom(dir, part[i].name, 0x1000, part[i].crc);
        for (size_t r = 0; r < sizeof range / sizeof range[0]; r++)
            for (unsigned a = range[r].from; a <= range[r].to; a++)
                if (a >= part[i].base && a < part[i].base + 0x1000u)
                    program[a] = p[a - part[i].base];
        free(p);
    }
    printf("  original credits restored from %s\n", dir);
}

int main(int argc, char **argv)
{
    const char *roms = argc > 1 ? argv[1] : "roms";
    const char *out  = argc > 2 ? argv[2] : "assets";
    const char *original = argc > 3 ? argv[3] : "roms_cr";

    printf("Crush Roller asset extractor\n  roms: %s\n  out : %s\n", roms, out);

    static const struct { const char *name; uint32_t crc; } prg[4] = {
        {"cr1.bin", 0xe2e84cd1}, {"cr2.bin", 0xec020e6f},
        {"cr3.bin", 0xd4455f27}, {"cr4.bin", 0x9936ae06},
    };
    static uint8_t program[0x4000];
    for (int i = 0; i < 4; i++) {
        uint8_t *p = load_rom(roms, prg[i].name, 0x1000, prg[i].crc);
        memcpy(program + i * 0x1000, p, 0x1000);
        free(p);
    }
    restore_credits(original, program);
    uint8_t *tile_rom = load_rom(roms, "maketrax.5e", 4096, 0x91bad2da);
    uint8_t *spr_rom  = load_rom(roms, "maketrax.5f", 4096, 0xaea79f55);
    uint8_t *pal_prom = load_rom(roms, "82s123.7f",   32,   0x2fc650bd);
    uint8_t *clut     = load_rom(roms, "2s140.4a",    256,  0x63efb927);
    uint8_t *snd_prom = load_rom(roms, "82s126.1m",   256,  0xa9cc86bf);

    RGB pal[16];
    decode_palette(pal_prom, pal);

    enum { NTILE = 256, NSPR = 64 };
    static uint8_t tiles[NTILE * 64], spr[NSPR * 256], waves[8 * 32];
    for (int i = 0; i < NTILE; i++) { decode_tile(tile_rom + i*16, tiles + i*64);  rotate(tiles + i*64, 8); }
    for (int i = 0; i < NSPR;  i++) { decode_sprite(spr_rom + i*64, spr + i*256); rotate(spr + i*256, 16); }
    for (int i = 0; i < 8 * 32; i++) waves[i] = snd_prom[i] & 0x0f;

    sheet(out, "tiles.png",   tiles, 8,  NTILE, pal, clut, 1);
    sheet(out, "sprites.png", spr,   16, NSPR,  pal, clut, 1);

    /* gfx.dat: "CRAS" | palette 16*RGB | clut 256 | tiles | sprites | waves |
     * program ROM (the translated code still reads its data tables from it). */
    char path[1024];
    snprintf(path, sizeof path, "%s/gfx.dat", out);
    FILE *f = fopen(path, "wb");
    if (!f) { fprintf(stderr, "ERROR: cannot write %s\n", path); return 1; }
    int ok = fwrite("CRAS", 1, 4, f) == 4
          && fwrite(pal, sizeof(RGB), 16, f) == 16
          && fwrite(clut, 1, 256, f) == 256
          && fwrite(tiles, 1, sizeof tiles, f) == sizeof tiles
          && fwrite(spr, 1, sizeof spr, f) == sizeof spr
          && fwrite(waves, 1, sizeof waves, f) == sizeof waves
          && fwrite(program, 1, sizeof program, f) == sizeof program;
    if (fclose(f) != 0 || !ok) { fprintf(stderr, "ERROR: writing %s\n", path); return 1; }
    printf("  wrote %s\n", path);
    return 0;
}
