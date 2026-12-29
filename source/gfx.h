// DS Mycelium - petites primitives de dessin sur bitmaps 8 bits (256 x 192)
// On dessine dans des tampons en RAM, puis on les copie en VRAM par DMA
// (la VRAM n'accepte pas les ecritures 8 bits).
#pragma once
#include <nds.h>

#define SCR_W 256
#define SCR_H 192
#define SCR_BYTES (SCR_W * SCR_H)

// sinus sur 1024 pas par tour, en virgule fixe 4.12
extern s16 sinTab[1024];
void gfxInitTrig(void);
static inline int isin(int a) { return sinTab[a & 1023]; }
static inline int icos(int a) { return sinTab[(a + 256) & 1023]; }

static inline void gfxPix(u8 *buf, int x, int y, u8 c) {
    if ((unsigned)x < SCR_W && (unsigned)y < SCR_H) buf[y * SCR_W + x] = c;
}
void gfxLine(u8 *buf, int x0, int y0, int x1, int y1, u8 c);
void gfxRect(u8 *buf, int x, int y, int w, int h, u8 c);
void gfxCircle(u8 *buf, int cx, int cy, int r, u8 c);
// Police 8x8 de libnds (bitmap 1 bit, retro)
void gfxText(u8 *buf, int x, int y, const char *s, u8 c);
static inline int gfxTextW(const char *s) { int n = 0; while (s[n]) n++; return n * 8; }
void gfxUpload(const u8 *buf, u16 *vram);
