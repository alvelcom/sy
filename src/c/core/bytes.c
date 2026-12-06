#include "core/bytes.h"

void FixedBytesAppendRune(Bytes *buf, rune r) {
    rune rune1Max = (1<<7) - 1;
    rune rune2Max = (1<<11) - 1;
    rune rune3Max = (1<<16) - 1;
    rune runeMax  = 0x10FFFF;
    rune surrogateMin = 0xD800;
    rune surrogateMax = 0xDFFF;

    Bytes b = *buf;
    if (r <= rune1Max) {
        APPEND_LOCAL(b, r);
    } else if (r <= rune2Max) {
        APPEND_LOCAL(b, 0b11000000 | (r>>6));
        APPEND_LOCAL(b, 0b10000000 | (r&0b00111111));
    } else if (r < surrogateMin || (surrogateMax < r && r <= rune3Max)) {
        APPEND_LOCAL(b, 0b11100000 | (r>>12));
        APPEND_LOCAL(b, 0b10000000 | ((r>>6)&0b00111111));
        APPEND_LOCAL(b, 0b10000000 | (r&0b00111111));
    } else if (r > rune3Max && r <= runeMax) {
        APPEND_LOCAL(b, 0b11110000 | (r>>18));
        APPEND_LOCAL(b, 0b10000000 | ((r>>12)&0b00111111));
        APPEND_LOCAL(b, 0b10000000 | ((r>>6)&0b00111111));
        APPEND_LOCAL(b, 0b10000000 | (r&0b00111111));
    } else {
        // error, put U+FFFD
        APPEND_LOCAL(b, 0xEF);
        APPEND_LOCAL(b, 0xBF);
        APPEND_LOCAL(b, 0xBD);
    }
    *buf = b;
}
