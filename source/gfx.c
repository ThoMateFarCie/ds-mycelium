#include "gfx.h"
#include <math.h>
#include <stdlib.h>

s16 sinTab[1024];

// police 8x8 fournie par libnds (256 caracteres, 1 bit par pixel, bit 0 = pixel de gauche)
extern const u8 default_font_bin[];

void gfxInitTrig(void) {
    for (int i = 0; i < 1024; i++)
        sinTab[i] = (s16)(sinf(i * 6.2831853f / 1024.0f) * 4096.0f);
}

void gfxLine(u8 *buf, int x0, int y0, int x1, int y1, u8 c) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for (;;) {
        gfxPix(buf, x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

void gfxRect(u8 *buf, int x, int y, int w, int h, u8 c) {
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) gfxPix(buf, i, j, c);
}

void gfxCircle(u8 *buf, int cx, int cy, int r, u8 c) {
    int steps = r * 6 + 8;   // assez de points pour un trait continu
    if (steps > 1024) steps = 1024;
    for (int i = 0; i < steps; i++) {
        int a = i * 1024 / steps;
        gfxPix(buf, cx + ((isin(a) * r) >> 12), cy - ((icos(a) * r) >> 12), c);
    }
}

void gfxText(u8 *buf, int x, int y, const char *s, u8 c) {
    for (; *s; s++, x += 8) {
        const u8 *g = default_font_bin + ((u8)*s) * 8;
        for (int row = 0; row < 8; row++) {
            u8 bits = g[row];
            for (int col = 0; col < 8; col++)
                if (bits & (1 << col)) gfxPix(buf, x + col, y + row, c);
        }
    }
}

void gfxUpload(const u8 *buf, u16 *vram) {
    DC_FlushRange(buf, SCR_BYTES);
    dmaCopyWords(3, buf, vram, SCR_BYTES);
}
