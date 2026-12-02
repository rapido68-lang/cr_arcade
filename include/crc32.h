/* crc32.h -- tiny CRC-32 (zlib polynomial) used to identify ROM files. */
#ifndef CRC32_H
#define CRC32_H
#include <stddef.h>
#include <stdint.h>

static inline uint32_t crc32_buf(const uint8_t *p, size_t n)
{
    uint32_t c = 0xffffffffu;
    while (n--) {
        c ^= *p++;
        for (int k = 0; k < 8; k++) c = (c >> 1) ^ (0xedb88320u & (0u - (c & 1u)));
    }
    return c ^ 0xffffffffu;
}
#endif
