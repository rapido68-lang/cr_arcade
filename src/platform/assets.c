#include "cr_assets.h"

#include <stdio.h>
#include <string.h>

int cr_assets_load(cr_assets *a, const char *path)
{
    char magic[4];
    FILE *f = fopen(path, "rb");

    if (!f) {
        fprintf(stderr, "cannot open %s (run the asset extractor first)\n", path);
        return 1;
    }
    /* cr_assets holds only byte arrays, so it matches the file layout */
    int ok = fread(magic, 1, 4, f) == 4 && memcmp(magic, "CRAS", 4) == 0
          && fread(a, 1, sizeof *a, f) == sizeof *a;
    fclose(f);
    if (!ok) {
        fprintf(stderr, "%s is damaged or from another version\n", path);
        return 2;
    }
    return 0;
}
