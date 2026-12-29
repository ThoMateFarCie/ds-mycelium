// DS Mycelium - on seme un son, il pousse comme un mycelium.
//
// Ecran du bas (tactile) : le terreau.
//   - toucher un endroit vide : semer une spore (hauteur = position verticale)
//   - toucher pres du reseau et glisser : guider et nourrir les filaments
//   - R + stylet : couper
// Ecran du haut : le reseau vu en 3D, sous une pluie de neons.
// L : panneau de potars (SOUND / SPACE / MYCELIUM / MIX).
//
// Musique : chaque colonie tient une nappe (sa note) ; chaque embranchement
// fait naitre une note voisine dans la gamme, jouee (ou non, selon MELODY)
// par la voix de melodie. Quand deux reseaux se touchent, ils fusionnent :
// une tierce sonne et le filtre des nappes s'ouvre.

#include <nds.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "gfx.h"
#include "synth.h"

// ------------------------------------------------------------ couleurs

enum {
    C_BLACK = 0, C_WHITE, C_GRAY, C_DARK, C_TRACK, C_ACCENT, C_RAIN, C_RAIN2,
    C_CUT, C_GRID, C_SOIL, C_GRID2, C_TRAIL, C_TRAIL2,
    C_COL = 16,          // 6 colonies x 8 niveaux de lumiere
};
#define MAX_COL 6
#define COLC(c, l) (C_COL + (c) * 8 + (l))

static const u8 hueRGB[MAX_COL][3] = {
    { 6, 24, 31 },    // cyan neon
    { 31, 9, 22 },    // magenta
    { 31, 19, 6 },    // ambre
    { 8, 30, 20 },    // vert d'eau
    { 19, 11, 31 },   // violet
    { 31, 10, 9 },    // rouge
};

static u16 rgbMix(const u8 *c, int b, int w) {
    // b : luminosite 0..256, w : blanchiment 0..256
    int r = c[0] * b / 256, g = c[1] * b / 256, bl = c[2] * b / 256;
    r += (31 - r) * w / 256; g += (31 - g) * w / 256; bl += (31 - bl) * w / 256;
    return RGB15(r > 31 ? 31 : r, g > 31 ? 31 : g, bl > 31 ? 31 : bl);
}

// ------------------------------------------------------------ hasard

static u32 rngState = 0x9E3779B9;
static int rnd(int n) {
    rngState ^= rngState << 13; rngState ^= rngState >> 17; rngState ^= rngState << 5;
    return n > 0 ? (int)(rngState % (u32)n) : 0;
}
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

// ------------------------------------------------------------ gammes

typedef struct { const char *name; int n; int st[7]; } Scale;
static const Scale scales[] = {
    { "AEOLIAN",  7, { 0, 2, 3, 5, 7, 8, 10 } },
    { "DORIAN",   7, { 0, 2, 3, 5, 7, 9, 10 } },
    { "PHRYGIAN", 7, { 0, 1, 3, 5, 7, 8, 10 } },
    { "MINOR PENTA", 5, { 0, 3, 5, 7, 10 } },
    { "HIRAJOSHI", 5, { 0, 2, 3, 7, 8 } },
};
#define NSCALES ((int)(sizeof(scales) / sizeof(scales[0])))
static int scaleIdx = 0;
static const char *noteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

static int degSemi(int deg) {
    const Scale *s = &scales[scaleIdx];
    int oct = deg >= 0 ? deg / s->n : -((-deg + s->n - 1) / s->n);
    int i = deg - oct * s->n;
    return oct * 12 + s->st[i];
}

// ------------------------------------------------------------ ecrans

static u8 botBuf[SCR_BYTES] __attribute__((aligned(32)));
static u8 topBuf[SCR_BYTES] __attribute__((aligned(32)));
static u8 soilBuf[SCR_BYTES] __attribute__((aligned(32)));
static u16 *botVram, *topVram;
static u32 frame = 0;

static char msgText[40];
static int msgTime = 0;
static void showMsg(const char *s) { strncpy(msgText, s, sizeof(msgText) - 1); msgTime = 100; }

// ------------------------------------------------------------ mycelium

#define MAX_SEG 1800
#define MAX_TIP 48
#define TIPS_PER_COL 14
#define GRID_W 64
#define GRID_H 48

typedef struct { s16 x0, y0, x1, y1; s8 col; u32 born; } Seg;
typedef struct {
    int alive, col;
    int x, y;           // 8.8
    int ang;            // 0..1023
    int energy;         // 8.8 px restants
    int dist;           // 8.8 px depuis le dernier embranchement
    int sx, sy;         // debut du segment en cours (px)
    int deg;            // degre dans la gamme
    int fed;            // nourri par le stylet (images)
    int trail;          // chemin de seve suivi (-1 = aucun)
    u32 born;
} Tip;
typedef struct {
    int alive, x, y, deg, padDeg;
    u32 born;
    int tips, segs, vigor;
    int slot;           // nappe attribuee (-1 = aucune)
    int reserve;        // repousses possibles une fois toutes les pointes mortes
    int flash;          // 0..255
} Colony;

static Seg segs[MAX_SEG];
static int segNext = 0;
static Tip tips[MAX_TIP];
static Colony cols[MAX_COL];
static u8 gridOwner[GRID_H][GRID_W];
static u16 gridStamp[GRID_H][GRID_W];
static int slotOwner[NPADS] = { -1, -1, -1 };
static int paused = 0;
static u32 lastLead = 0, lastFusion = 0;

static int segLife(void) { return 600 + knobs[K_LIFE] * 50; }      // 10 .. 62 s

// petites lueurs qui montent dans la vue 3D (une par note jouee)
#define MAX_FLARE 16
typedef struct { int x, y, h, life, col; } Flare;
static Flare flares[MAX_FLARE];
static void addFlare(int x, int y, int col) {
    for (int i = 0; i < MAX_FLARE; i++)
        if (flares[i].life <= 0) { flares[i] = (Flare){ x, y, 0, 120, col }; return; }
}
// ondes de fusion sur le terreau
#define MAX_RIPPLE 8
typedef struct { int x, y, r, col; } Ripple;
static Ripple ripples[MAX_RIPPLE];
static void addRipple(int x, int y, int col) {
    for (int i = 0; i < MAX_RIPPLE; i++)
        if (ripples[i].r <= 0) { ripples[i] = (Ripple){ x, y, 1, col }; return; }
}

static void playLead(int deg, int x, int y, int col, int vel) {
    synthLead(synthRoot + 24 + degSemi(deg), vel, 16 + x * 96 / SCR_W);
    lastLead = frame;
    addFlare(x, y, col);
    cols[col].flash = 255;
}

static int newTip(int col, int x, int y, int ang, int energy, int deg) {
    for (int i = 0; i < MAX_TIP; i++) {
        Tip *t = &tips[i];
        if (t->alive) continue;
        memset(t, 0, sizeof(*t));
        t->alive = 1; t->col = col;
        t->x = x << 8; t->y = y << 8; t->sx = x; t->sy = y;
        t->ang = ang & 1023; t->energy = energy; t->deg = deg;
        t->dist = rnd(20) << 8;
        t->born = frame;
        t->trail = -1;
        return i;
    }
    return -1;
}

static void killColony(int c) {
    for (int i = 0; i < MAX_TIP; i++) if (tips[i].alive && tips[i].col == c) tips[i].alive = 0;
}

static void sow(int x, int y) {
    // une place libre, sinon on remplace la colonie la plus ancienne
    int c = -1;
    for (int i = 0; i < MAX_COL; i++) if (!cols[i].alive) { c = i; break; }
    if (c < 0) {
        c = 0;
        for (int i = 1; i < MAX_COL; i++) if (cols[i].born < cols[c].born) c = i;
        killColony(c);
        for (int s = 0; s < MAX_SEG; s++) if (segs[s].col == c) segs[s].col = -1;
        if (cols[c].slot >= 0) { synthPad(cols[c].slot, synthRoot + 12, 0, 64); slotOwner[cols[c].slot] = -1; }
    }
    Colony *k = &cols[c];
    memset(k, 0, sizeof(*k));
    k->alive = 1; k->x = x; k->y = y; k->born = frame; k->slot = -1;
    k->deg = (SCR_H - 1 - y) * 8 / SCR_H;          // haut de l'ecran = aigu
    k->padDeg = k->deg;
    k->flash = 255;
    int energy = (90 + knobs[K_LIFE] * 5) << 8;
    k->reserve = 2 + knobs[K_LIFE] / 10;
    int a0 = rnd(1024), n = 3;
    for (int i = 0; i < n; i++)
        newTip(c, x, y, a0 + i * 1024 / n + rnd(80) - 40, energy, k->deg);
    if (knobs[K_MELODY] > 0) playLead(k->deg, x, y, c, 20 + knobs[K_MELODY] / 2);
    addRipple(x, y, c);
}

static void addSeg(int x0, int y0, int x1, int y1, int col) {
    Seg *s = &segs[segNext];
    segNext = (segNext + 1) % MAX_SEG;
    s->x0 = x0; s->y0 = y0; s->x1 = x1; s->y1 = y1; s->col = col; s->born = frame;
    int gx = clampi(x1 >> 2, 0, GRID_W - 1), gy = clampi(y1 >> 2, 0, GRID_H - 1);
    gridOwner[gy][gx] = col + 1;
    gridStamp[gy][gx] = (u16)(frame >> 4);
}

static void onBranch(Tip *parent, Tip *child) {
    Colony *k = &cols[child->col];
    int x = child->x >> 8, y = child->y >> 8;
    int mel = knobs[K_MELODY];
    int minGap = 24 + (63 - mel) * 4;
    if (mel > 0 && frame - lastLead >= (u32)minGap && rnd(100) < 8 + mel * 3 / 2) {
        playLead(child->deg, x, y, child->col, 18 + rnd(18) + mel / 3);
    } else if (rnd(100) < 22) {
        k->padDeg = clampi(child->deg, -2, 9);     // la nappe glisse vers la note voisine
        k->flash = k->flash > 120 ? k->flash : 120;
    }
    (void)parent;
}

static void onFusion(Tip *t, int other) {
    int x = t->x >> 8, y = t->y >> 8;
    cols[t->col].flash = cols[other].flash = 255;
    addRipple(x, y, t->col);
    if (frame - lastFusion > 50) {
        synthBloom(34);
        if (knobs[K_MELODY] > 0) playLead(t->deg + 2, x, y, t->col, 24 + knobs[K_MELODY] / 3);
        lastFusion = frame;
    }
}

// ------------------------------------------------------------ chemins de seve (dessin)
// On dessine un chemin au stylet. Une hyphe "coureuse" le suit point par point ;
// la hauteur du trace (haut = aigu) devient une melodie lente, jouee au rythme
// de la pousse. Partir du reseau : la colonie touchee envoie la coureuse.
// Partir du vide : une spore est semee au debut du trace.
#define MAX_TRAIL 4
#define TRAIL_PTS 128
typedef struct {
    int used, col, n, head, runner, lastDeg, fade;
    s16 x[TRAIL_PTS], y[TRAIL_PTS];
    u32 born;
} Trail;
static Trail trails[MAX_TRAIL];
static int trailCur = -1;

static int trailDeg(int y) { return (SCR_H - 1 - y) * 12 / SCR_H - 2; }    // -2 .. 9

static int trailBegin(int x, int y, int col) {
    int t = -1;
    for (int i = 0; i < MAX_TRAIL; i++) if (!trails[i].used) { t = i; break; }
    if (t < 0) {
        t = 0;
        for (int i = 1; i < MAX_TRAIL; i++) if (trails[i].born < trails[t].born) t = i;
        if (trails[t].runner >= 0 && tips[trails[t].runner].trail == t) tips[trails[t].runner].trail = -1;
    }
    Trail *tr = &trails[t];
    tr->used = 1; tr->col = col; tr->n = 1; tr->head = 0; tr->runner = -1; tr->lastDeg = -99; tr->fade = 0;
    tr->x[0] = x; tr->y[0] = y; tr->born = frame;
    return t;
}

static void trailAdd(int t, int x, int y) {
    Trail *tr = &trails[t];
    if (tr->n >= TRAIL_PTS) return;
    int dx = x - tr->x[tr->n - 1], dy = y - tr->y[tr->n - 1];
    if (dx * dx + dy * dy < 16) return;
    tr->x[tr->n] = x; tr->y[tr->n] = y; tr->n++;
}

static void sow(int x, int y);
static int newTip(int col, int x, int y, int ang, int energy, int deg);

static void trailLaunch(int t) {
    Trail *tr = &trails[t];
    if (tr->n < 3) { tr->used = 0; return; }
    if (tr->col < 0) {                       // parti du vide : on seme au debut du trace
        sow(tr->x[0], tr->y[0]);
        int best = -1;
        for (int c = 0; c < MAX_COL; c++)
            if (cols[c].alive && (best < 0 || cols[c].born > cols[best].born)) best = c;
        tr->col = best;
    }
    if (tr->col < 0 || !cols[tr->col].alive) { tr->used = 0; return; }
    int dx = tr->x[1] - tr->x[0], dy = tr->y[1] - tr->y[0];
    int ang = (int)(atan2f(dy, dx) * 1024.0f / 6.2831853f) & 1023;
    int ti = newTip(tr->col, tr->x[0], tr->y[0], ang, 200 << 8, trailDeg(tr->y[0]));
    if (ti < 0) { tr->used = 0; return; }
    tips[ti].trail = t;
    tr->runner = ti;
    tr->head = 1;
    cols[tr->col].flash = 255;
}

static void playLead(int deg, int x, int y, int col, int vel);

// la coureuse vise le prochain point du chemin ; renvoie 1 si elle le suit
static int followTrail(Tip *t, int *step) {
    Trail *tr = &trails[t->trail];
    if (!tr->used || tr->runner != (int)(t - tips)) { t->trail = -1; return 0; }
    int px = t->x >> 8, py = t->y >> 8;
    int dx = tr->x[tr->head] - px, dy = tr->y[tr->head] - py;
    if (dx * dx + dy * dy < 12) {
        // point atteint : la hauteur devient une note
        int deg = trailDeg(tr->y[tr->head]);
        if (deg != tr->lastDeg && frame - lastLead >= 5) {
            playLead(deg, px, py, t->col, 26 + rnd(14) + knobs[K_MELODY] / 4);
            tr->lastDeg = deg;
            t->deg = deg;
            cols[t->col].padDeg = clampi(deg, -2, 9);
        }
        if (++tr->head >= tr->n) { t->trail = -1; tr->fade = 1; return 0; }
        dx = tr->x[tr->head] - px; dy = tr->y[tr->head] - py;
    }
    int cross = icos(t->ang) * dy - isin(t->ang) * dx;
    int dot = icos(t->ang) * dx + isin(t->ang) * dy;
    int turn = dot < 0 ? 60 : 26;
    t->ang = (t->ang + (cross > 0 ? turn : -turn)) & 1023;
    *step = *step * 2 + 40;                        // la coureuse va plus vite que les autres
    if (t->energy < (80 << 8)) t->energy = 80 << 8;
    t->fed = 4;
    return 1;
}

static void stepTrails(void) {
    for (int i = 0; i < MAX_TRAIL; i++) {
        Trail *tr = &trails[i];
        if (!tr->used || i == trailCur) continue;
        if (tr->runner >= 0 && (!tips[tr->runner].alive || tips[tr->runner].trail != i)) { tr->runner = -1; tr->fade = 1; }
        if (tr->runner < 0 && !tr->fade && frame - tr->born > 30) tr->fade = 1;
        if (tr->fade && ++tr->fade > 90) tr->used = 0;
    }
}

static void drawTrails(void) {
    for (int i = 0; i < MAX_TRAIL; i++) {
        Trail *tr = &trails[i];
        if (!tr->used) continue;
        u8 c = tr->fade > 45 ? C_TRAIL2 : C_TRAIL;
        if (i == trailCur) {
            for (int k = 1; k < tr->n; k++) gfxLine(botBuf, tr->x[k - 1], tr->y[k - 1], tr->x[k], tr->y[k], C_TRAIL);
            continue;
        }
        if (tr->fade) continue;
        for (int k = tr->head; k < tr->n; k++) {      // ce qui reste a parcourir, en pointilles
            gfxPix(botBuf, tr->x[k], tr->y[k], c);
            if ((k & 3) == 0) gfxPix(botBuf, tr->x[k] + 1, tr->y[k], c);
        }
    }
}

static void growTip(Tip *t, int guiding, int penX, int penY) {
    int step = 4 + knobs[K_GROWTH] * 2;            // 8.8 px par image (~12 px/s par defaut)
    int dx = 0, dy = 0, d2 = 1 << 30;
    if (guiding) {
        dx = penX - (t->x >> 8); dy = penY - (t->y >> 8);
        d2 = dx * dx + dy * dy;
    }
    // errance (l'orage agite les filaments : ils zigzaguent et poussent plus vite)
    int st = synthStorm();
    int runner = t->trail >= 0 && followTrail(t, &step);
    if (!runner) t->ang = (t->ang + rnd(37 + st / 2) - (18 + st / 4)) & 1023;
    step = step * (256 + st) / 256;
    if (d2 < 72 * 72) {
        // le stylet attire et nourrit : on tourne vers lui (produit vectoriel)
        int cross = icos(t->ang) * dy - isin(t->ang) * dx;
        t->ang = (t->ang + (cross > 0 ? 9 : -9)) & 1023;
        t->energy += 80;
        t->fed = 20;
        step = step * 2;
    }
    if (t->fed) t->fed--;
    t->x += (icos(t->ang) * step) >> 12;
    t->y += (isin(t->ang) * step) >> 12;
    // bords : le filament s'arrete au bord du terreau
    int px = t->x >> 8, py = t->y >> 8;
    if (px < 1 || px > SCR_W - 2 || py < 1 || py > SCR_H - 2) {
        addSeg(t->sx, t->sy, clampi(px, 0, SCR_W - 1), clampi(py, 0, SCR_H - 1), t->col);
        t->alive = 0;
        return;
    }
    t->energy -= step;
    t->dist += step;

    // segment toutes les ~4 px
    int ddx = px - t->sx, ddy = py - t->sy;
    if (ddx * ddx + ddy * ddy >= 16) {
        // croisement : autre colonie vivante = fusion, meme colonie = on s'ecarte
        int gx = clampi(px >> 2, 0, GRID_W - 1), gy = clampi(py >> 2, 0, GRID_H - 1);
        int o = gridOwner[gy][gx];
        int age = (u16)((frame >> 4) - gridStamp[gy][gx]);
        int fresh = o && age < (segLife() >> 4);
        addSeg(t->sx, t->sy, px, py, t->col);
        t->sx = px; t->sy = py;
        if (!runner && fresh && o - 1 != t->col && cols[o - 1].alive) {
            onFusion(t, o - 1);
            t->alive = 0;                         // anastomose : les deux filaments se soudent
            return;
        }
        if (!runner && fresh && o - 1 == t->col && age > 6 && frame - t->born > 30)
            t->ang = (t->ang + (rnd(2) ? 200 : -200)) & 1023;
    }
    if (t->energy <= 0) { t->alive = 0; return; }

    // embranchement
    int branchDist = (112 - knobs[K_BRANCH] * 3 / 2) << 8;   // 112 .. 18 px
    if (t->dist > branchDist) {
        t->dist = rnd(branchDist / 2);
        Colony *k = &cols[t->col];
        if (k->tips < TIPS_PER_COL) {
            static const int steps[4] = { -2, -1, 1, 2 };
            int deg = clampi(t->deg + steps[rnd(4)], -3, 11);
            int side = rnd(2) ? 1 : -1;
            int ci = newTip(t->col, px, py, t->ang + side * (90 + rnd(110)), t->energy * 2 / 3, deg);
            if (ci >= 0) {
                t->energy = t->energy * 4 / 5;
                t->ang = (t->ang - side * (20 + rnd(40))) & 1023;
                k->tips++;
                onBranch(t, &tips[ci]);
            }
        }
    }
}

static void cutAt(int x, int y) {
    for (int i = 0; i < MAX_TIP; i++) {
        Tip *t = &tips[i];
        if (!t->alive) continue;
        int dx = (t->x >> 8) - x, dy = (t->y >> 8) - y;
        if (dx * dx + dy * dy < 100) t->alive = 0;
    }
    for (int s = 0; s < MAX_SEG; s++) {
        Seg *g = &segs[s];
        if (g->col < 0) continue;
        int mx = (g->x0 + g->x1) / 2 - x, my = (g->y0 + g->y1) / 2 - y;
        if (mx * mx + my * my < 64) g->col = -1;
    }
    for (int gy = (y >> 2) - 2; gy <= (y >> 2) + 2; gy++)
        for (int gx = (x >> 2) - 2; gx <= (x >> 2) + 2; gx++)
            if ((unsigned)gx < GRID_W && (unsigned)gy < GRID_H) gridOwner[gy][gx] = 0;
}

static void stepMycelium(int guiding, int penX, int penY) {
    if (!paused)
        for (int i = 0; i < MAX_TIP; i++) if (tips[i].alive) growTip(&tips[i], guiding, penX, penY);

    // bilan par colonie
    int L = segLife();
    for (int c = 0; c < MAX_COL; c++) { cols[c].tips = 0; cols[c].segs = 0; }
    for (int i = 0; i < MAX_TIP; i++) if (tips[i].alive) cols[tips[i].col].tips++;
    for (int s = 0; s < MAX_SEG; s++) {
        Seg *g = &segs[s];
        if (g->col < 0) continue;
        if (!paused && (int)(frame - g->born) > L) { g->col = -1; continue; }
        cols[g->col].segs++;
    }
    if (paused) for (int s = 0; s < MAX_SEG; s++) if (segs[s].col >= 0) segs[s].born++;   // le temps s'arrete

    int presence = 0;
    for (int c = 0; c < MAX_COL; c++) {
        Colony *k = &cols[c];
        if (!k->alive) continue;
        if (k->flash > 0) k->flash -= 6;
        if (k->flash < 0) k->flash = 0;
        k->vigor = clampi(k->tips * 7 + k->segs / 6, 0, 63);
        if (k->tips == 0 && k->segs == 0 && frame - k->born > 30) {
            k->alive = 0;
            if (k->slot >= 0) { synthPad(k->slot, synthRoot + 12 + degSemi(k->padDeg), 0, 64); slotOwner[k->slot] = -1; k->slot = -1; }
            continue;
        }
        // repousse : un vieux filament se remet a pousser (le reseau vit longtemps)
        if (!paused && k->tips == 0 && k->segs > 16 && k->reserve > 0 && rnd(200) == 0) {
            int start = rnd(MAX_SEG);
            for (int j = 0; j < MAX_SEG; j++) {
                Seg *g = &segs[(start + j) % MAX_SEG];
                if (g->col != c) continue;
                static const int steps[4] = { -2, -1, 1, 2 };
                int ti = newTip(c, g->x1, g->y1, rnd(1024), (60 + knobs[K_LIFE] * 4) << 8,
                                clampi(k->padDeg + steps[rnd(4)], -3, 11));
                if (ti >= 0) { k->reserve--; onBranch(0, &tips[ti]); }
                break;
            }
        }
        presence += k->vigor;
    }
    synthSetPresence(clampi(presence, 0, 63));

    // nappes : les 3 colonies les plus vigoureuses
    for (int c = 0; c < MAX_COL; c++) {
        Colony *k = &cols[c];
        if (!k->alive || k->slot >= 0) continue;
        int s = -1;
        for (int i = 0; i < NPADS; i++) if (slotOwner[i] < 0) { s = i; break; }
        if (s < 0) {
            int weakest = -1;
            for (int i = 0; i < NPADS; i++)
                if (weakest < 0 || cols[slotOwner[i]].vigor < cols[slotOwner[weakest]].vigor) weakest = i;
            if (cols[slotOwner[weakest]].vigor + 12 < k->vigor) {
                cols[slotOwner[weakest]].slot = -1;
                s = weakest;
            }
        }
        if (s >= 0) { slotOwner[s] = c; k->slot = s; }
    }
    for (int i = 0; i < NPADS; i++) {
        int c = slotOwner[i];
        if (c < 0) continue;
        Colony *k = &cols[c];
        int lv = k->tips ? 22 + k->vigor * 41 / 63 : k->segs * 63 / 160;
        synthPad(i, synthRoot + 12 + degSemi(k->padDeg), clampi(lv, 0, 63), 16 + k->x * 96 / SCR_W);
    }
}

// aigus lointains : toutes les 5 a 9 s, une note haute de l'accord de la colonie dominante
static void stepAir(void) {
    static u32 next = 0;
    if (frame < next) return;
    next = frame + 300 + rnd(240);
    int best = -1;
    for (int c = 0; c < MAX_COL; c++)
        if (cols[c].alive && (best < 0 || cols[c].vigor > cols[best].vigor)) best = c;
    int deg = best >= 0 ? cols[best].padDeg : 0;
    static const int tones[6] = { 0, 2, 4, 7, 4, 9 };
    int semi = synthRoot + 48 + degSemi(deg + tones[rnd(6)]);
    while (semi > 98) semi -= 12;
    synthAir(semi);
}

static void clearAll(void) {
    for (int i = 0; i < MAX_TIP; i++) tips[i].alive = 0;
    for (int s = 0; s < MAX_SEG; s++) segs[s].col = -1;
    memset(gridOwner, 0, sizeof(gridOwner));
}

// ------------------------------------------------------------ palettes

static void updatePalettes(void) {
    for (int c = 0; c < MAX_COL; c++) {
        int fl = cols[c].alive ? cols[c].flash : 0;
        for (int l = 0; l < 8; l++) {
            int b = 20 + l * l * 236 / 49;                // courbe : les vieux filaments restent sombres
            b += fl * (l + 1) / 16;
            int w = l == 7 ? 70 + fl / 3 : fl * l / 40;
            u16 v = rgbMix(hueRGB[c], b > 256 ? 256 : b, w > 256 ? 256 : w);
            BG_PALETTE[COLC(c, l)] = v;
            BG_PALETTE_SUB[COLC(c, l)] = v;
        }
    }
    int bl = synthBloomLevel() + (synthEarthMode ? synthEarthLevel() / 3 : 0);   // le sol respire avec la basse
    if (bl > 255) bl = 255;
    u16 grid = RGB15(3 + bl / 40, 2 + bl / 64, 6 + bl / 30);
    BG_PALETTE_SUB[C_GRID] = grid;
    BG_PALETTE_SUB[C_GRID2] = RGB15(2 + bl / 60, 1, 4 + bl / 40);
    // eclair : le ciel du haut s'illumine
    int th = synthThunderLevel();
    int fl = th > 200 ? 20 : th / 14;
    BG_PALETTE_SUB[C_BLACK] = RGB15(fl * 2 / 3, fl * 2 / 3, fl);
    BG_PALETTE[C_BLACK] = RGB15(fl / 4, fl / 4, fl / 3);
    BG_PALETTE_SUB[C_RAIN] = RGB15(9 + fl / 2, 13 + fl / 2, 22 + fl / 3 > 31 ? 31 : 22 + fl / 3);
}

static void initPalettes(void) {
    u16 base[14] = {
        RGB15(0, 0, 0), RGB15(31, 31, 31), RGB15(13, 13, 16), RGB15(4, 4, 7),
        RGB15(6, 6, 9), RGB15(31, 21, 8), RGB15(9, 13, 22), RGB15(4, 6, 11),
        RGB15(31, 6, 6), RGB15(3, 2, 6), RGB15(3, 3, 5), RGB15(2, 1, 4),
        RGB15(26, 20, 10), RGB15(10, 8, 4),
    };
    for (int i = 0; i < 14; i++) { BG_PALETTE[i] = base[i]; BG_PALETTE_SUB[i] = base[i]; }
    // terreau : quelques grains sombres
    memset(soilBuf, C_BLACK, SCR_BYTES);
    for (int i = 0; i < 600; i++) soilBuf[rnd(SCR_BYTES)] = C_SOIL;
}

// ------------------------------------------------------------ ecran du bas

static int penMode = 0;    // 0 rien, 1 guide, 2 coupe, 3 stylet pose sur le reseau, 4 champignon qui pousse
static int penX = 0, penY = 0;

static int project(int x, int y, int h, int *sx, int *sy);
static void line3(int x0, int y0, int h0, int x1, int y1, int h1, u8 c);

// ------------------------------------------------------------ fructification
// Stylet maintenu immobile sur le reseau : un champignon pousse a cet endroit.
// Il tient un accord (tierce + quinte au-dessus de la note de sa colonie, sur les
// 2 voix de melodie) ; plus le chapeau grandit, plus le son s'ouvre (filtre et
// resonance des nappes). Au lacher, il projette ses spores : chacune sonne en
// retombant, et quelques-unes germent en nouvelles colonies.
#define MAX_FRUIT 3
#define FRUIT_HOLD 22            // images immobiles avant que le champignon naisse
typedef struct { int used, col, x, y, deg; int size; int life; int growing; } Fruit;   // size 0..256
static Fruit fruits[MAX_FRUIT];
static int fruitCur = -1, pressFrames = 0, pressX = 0, pressY = 0;
#define MAX_SPORE 40
typedef struct { int used, col, deg; float x, y, h, vx, vy, vh; } Spore;
static Spore spores[MAX_SPORE];

// colonie dont un filament (ou la spore) passe sous le stylet
static int networkAt(int x, int y) {
    int best = -1, bd = 9 * 9;
    for (int c = 0; c < MAX_COL; c++) {
        if (!cols[c].alive) continue;
        int dx = cols[c].x - x, dy = cols[c].y - y;
        if (dx * dx + dy * dy < bd) { bd = dx * dx + dy * dy; best = c; }
    }
    for (int s = 0; s < MAX_SEG; s++) {
        Seg *g = &segs[s];
        if (g->col < 0) continue;
        int dx = g->x1 - x, dy = g->y1 - y;
        if (dx * dx + dy * dy < bd) { bd = dx * dx + dy * dy; best = g->col; }
    }
    return best;
}

static void startFruit(int c, int x, int y) {
    int f = -1;
    for (int i = 0; i < MAX_FRUIT; i++) if (!fruits[i].used) { f = i; break; }
    if (f < 0) {                                    // remplace le plus fane
        f = 0;
        for (int i = 1; i < MAX_FRUIT; i++) if (fruits[i].life < fruits[f].life) f = i;
    }
    fruits[f] = (Fruit){ 1, c, x, y, cols[c].padDeg, 8, 900, 1 };
    fruitCur = f;
    cols[c].flash = 255;
    addRipple(x, y, c);
}

static void releaseFruit(void) {
    if (fruitCur < 0) return;
    Fruit *fr = &fruits[fruitCur];
    fr->growing = 0;
    int n = 3 + fr->size * 10 / 256;                // gros chapeau = plus de spores
    for (int k = 0; k < n; k++) {
        for (int i = 0; i < MAX_SPORE; i++) {
            Spore *sp = &spores[i];
            if (sp->used) continue;
            float a = rnd(1024) * 6.2831853f / 1024.0f;
            float v = 0.3f + rnd(100) / 100.0f * (0.4f + fr->size / 256.0f);
            static const int steps[7] = { 0, 2, 4, 7, -3, 5, 9 };
            *sp = (Spore){ 1, fr->col, fr->deg + steps[rnd(7)], (float)fr->x, (float)fr->y,
                           10.0f + fr->size / 12.0f, cosf(a) * v, sinf(a) * v, 0.6f + rnd(60) / 100.0f };
            break;
        }
    }
    fruitCur = -1;
}

static void stepFruits(void) {
    float tens = 0;
    for (int i = 0; i < MAX_FRUIT; i++) {
        Fruit *fr = &fruits[i];
        if (!fr->used) continue;
        if (!cols[fr->col].alive) fr->growing = 0;
        if (fr->growing) {
            if (fr->size < 256) fr->size += 1;      // ~4 s pour un chapeau complet
            Colony *k = &cols[fr->col];
            int vel = 18 + fr->size * 40 / 256;
            int pan = 16 + fr->x * 96 / SCR_W;
            synthLeadHold(0, synthRoot + 24 + degSemi(fr->deg + 2), vel, pan - 18);
            synthLeadHold(1, synthRoot + 24 + degSemi(fr->deg + 4), vel, pan + 18);
            k->flash = k->flash > 90 ? k->flash : 90;
            lastLead = frame;
            float t = fr->size / 256.0f;
            if (t > tens) tens = t;
        } else if (--fr->life <= 0) fr->used = 0;
    }
    synthTension(tens * 0.9f);
    // spores en vol : elles sonnent en retombant, quelques-unes germent
    for (int i = 0; i < MAX_SPORE; i++) {
        Spore *sp = &spores[i];
        if (!sp->used) continue;
        sp->x += sp->vx; sp->y += sp->vy; sp->h += sp->vh;
        sp->vh -= 0.045f;
        if (sp->h > 0) continue;
        sp->used = 0;
        int x = (int)sp->x, y = (int)sp->y;
        if (x < 4 || x > SCR_W - 5 || y < 4 || y > SCR_H - 5) continue;
        if (frame - lastLead > 6) playLead(sp->deg, x, y, sp->col, 14 + rnd(20));
        addRipple(x, y, sp->col);
        int freeCol = 0;
        for (int c = 0; c < MAX_COL; c++) freeCol |= !cols[c].alive;
        if (freeCol && rnd(100) < 18) sow(x, y);     // germination
    }
}

static void drawFruitsSoil(void) {
    // vu du dessus : chapeau (cercle) et lamelles qui rayonnent
    for (int i = 0; i < MAX_FRUIT; i++) {
        Fruit *fr = &fruits[i];
        if (!fr->used) continue;
        int r = 2 + fr->size * 12 / 256;
        int lv = fr->growing ? 7 : clampi(fr->life * 7 / 900, 1, 6);
        u8 c = COLC(fr->col, lv);
        gfxCircle(botBuf, fr->x, fr->y, r, c);
        if (r > 4) gfxCircle(botBuf, fr->x, fr->y, r - 2, COLC(fr->col, lv > 2 ? lv - 2 : 1));
        for (int a = 0; a < 1024; a += 85)
            gfxLine(botBuf, fr->x + ((isin(a) * 2) >> 12), fr->y - ((icos(a) * 2) >> 12),
                    fr->x + ((isin(a) * (r - 1)) >> 12), fr->y - ((icos(a) * (r - 1)) >> 12), COLC(fr->col, lv > 3 ? lv - 3 : 1));
        gfxPix(botBuf, fr->x, fr->y, fr->growing ? C_WHITE : COLC(fr->col, lv));
    }
    for (int i = 0; i < MAX_SPORE; i++) {
        Spore *sp = &spores[i];
        if (!sp->used) continue;
        gfxPix(botBuf, (int)sp->x, (int)sp->y, C_WHITE);
        gfxPix(botBuf, (int)sp->x + 1, (int)sp->y, COLC(sp->col, 5));
    }
    if (penMode == 3 && pressFrames > 4) {          // le stylet se pose : un cercle se referme
        int r = 12 - pressFrames * 10 / FRUIT_HOLD;
        if (r > 1) gfxCircle(botBuf, pressX, pressY, r, C_ACCENT);
    }
}

static void drawFruits3D(void) {
    for (int i = 0; i < MAX_FRUIT; i++) {
        Fruit *fr = &fruits[i];
        if (!fr->used) continue;
        int lv = fr->growing ? 7 : clampi(fr->life * 7 / 900, 1, 6);
        int h = 4 + fr->size * 46 / 256, r = 3 + fr->size * 22 / 256;
        u8 c = COLC(fr->col, lv);
        line3(fr->x, fr->y, 0, fr->x, fr->y, h, c);                   // pied
        int px = 0, py = 0, ph = 0;
        for (int k = 0; k <= 12; k++) {                               // chapeau
            int a = k * 1024 / 12;
            int x = fr->x + ((isin(a) * r) >> 12), y = fr->y - ((icos(a) * r) >> 12);
            int hh = h - r / 3;
            if (k) line3(px, py, ph, x, y, hh, c);
            if ((k & 1) == 0) line3(x, y, hh, fr->x, fr->y, h + r / 3, COLC(fr->col, lv > 2 ? lv - 2 : 1));
            px = x; py = y; ph = hh;
        }
    }
    for (int i = 0; i < MAX_SPORE; i++) {
        Spore *sp = &spores[i];
        if (!sp->used) continue;
        int sx, sy;
        if (project((int)sp->x, (int)sp->y, (int)sp->h, &sx, &sy)) {
            gfxPix(topBuf, sx, sy, C_WHITE);
            gfxPix(topBuf, sx, sy + 1, COLC(sp->col, 5));
        }
    }
}

static void drawSoil(void) {
    memcpy(botBuf, soilBuf, SCR_BYTES);
    int L = segLife();
    for (int s = 0; s < MAX_SEG; s++) {
        Seg *g = &segs[s];
        if (g->col < 0) continue;
        int age = frame - g->born;
        int lv = 7 - age * 7 / L;
        if (age < 40) lv = 7;
        gfxLine(botBuf, g->x0, g->y0, g->x1, g->y1, COLC(g->col, clampi(lv, 1, 7)));
    }
    for (int c = 0; c < MAX_COL; c++) {
        Colony *k = &cols[c];
        if (!k->alive) continue;
        int r = 2 + (k->slot >= 0 ? synthPadLevel(k->slot) / 90 : 0);
        gfxCircle(botBuf, k->x, k->y, r, COLC(c, 6));
        gfxPix(botBuf, k->x, k->y, C_WHITE);
    }
    for (int i = 0; i < MAX_TIP; i++) {
        Tip *t = &tips[i];
        if (!t->alive) continue;
        int x = t->x >> 8, y = t->y >> 8;
        u8 c = COLC(t->col, 7);
        gfxPix(botBuf, x - 1, y, c); gfxPix(botBuf, x + 1, y, c);
        gfxPix(botBuf, x, y - 1, c); gfxPix(botBuf, x, y + 1, c);
        gfxPix(botBuf, x, y, t->fed ? C_ACCENT : C_WHITE);
    }
    for (int i = 0; i < MAX_RIPPLE; i++) {
        Ripple *r = &ripples[i];
        if (r->r <= 0) continue;
        int lv = 7 - r->r / 6;
        if (lv < 1) { r->r = 0; continue; }
        gfxCircle(botBuf, r->x, r->y, r->r, COLC(r->col, lv));
        if (frame & 1) r->r++;
    }
    drawTrails();
    drawFruitsSoil();
    if (penMode == 1) {
        for (int a = 0; a < 1024; a += 64)
            gfxPix(botBuf, penX + ((isin(a + frame * 4) * 10) >> 12), penY - ((icos(a + frame * 4) * 10) >> 12), C_ACCENT);
    } else if (penMode == 2) {
        gfxLine(botBuf, penX - 5, penY - 5, penX + 5, penY + 5, C_CUT);
        gfxLine(botBuf, penX - 5, penY + 5, penX + 5, penY - 5, C_CUT);
    }
    int any = 0;
    for (int c = 0; c < MAX_COL; c++) any |= cols[c].alive;
    if (!any) {
        const char *h = "TOUCH TO SOW";
        gfxText(botBuf, 128 - gfxTextW(h) / 2, 92, h, (frame / 40) & 1 ? C_GRAY : C_TRACK);
    }
    if (paused) gfxText(botBuf, 4, 182, "PAUSE", C_ACCENT);
    if (msgTime > 0) {
        msgTime--;
        gfxRect(botBuf, 0, 0, gfxTextW(msgText) + 8, 12, C_BLACK);
        gfxText(botBuf, 4, 2, msgText, C_WHITE);
    }
}

// ------------------------------------------------------------ basse naturelle
// Pas de rythme frappe : la basse respire (BREATH), ondule comme la houle (TIDE)
// ou gronde au loin (RUMBLE). Ici on choisit seulement sa note : toutes les
// 6 a 14 s, la tonique ou (selon FOLLOW) la note de la colonie dominante.
static const char *earthNames[EARTH_N] = { "OFF", "BREATH", "TIDE", "RUMBLE" };

static void stepEarth(void) {
    static u32 next = 0;
    if (frame < next) return;
    next = frame + 360 + rnd(480);
    int deg = 0;
    if (rnd(64) < knobs[K_FOLLOW]) {
        int best = -1;
        for (int k = 0; k < MAX_COL; k++)
            if (cols[k].alive && (best < 0 || cols[k].vigor > cols[best].vigor)) best = k;
        if (best >= 0) deg = cols[best].padDeg;
    }
    int semi = degSemi(deg);
    while (semi > 7) semi -= 12;
    while (semi < -5) semi += 12;
    synthEarthNote(synthRoot + semi);
}

// ------------------------------------------------------------ panneau de potars

static const char *rowNames[8] = { "SOUND", "SPACE", "MYCEL", "MIX", "EARTH", "GROUND", "RAIN", "STORM" };
static const char *knobNames[NKNOBS] = {
    "ATTACK", "TAIL", "FILTER", "VIBRA",
    "ECHO", "FDBK", "DRIFT", "GLIDE",
    "GROWTH", "BRANCH", "LIFE", "MELODY",
    "PAD", "LEAD", "BASS", "AIR",
    "RATE", "CHAOS", "DEPTH", "SUB",
    "TONE", "BREATH", "BEAT", "FOLLOW",
    "LEVEL", "TONE", "DENSE", "DROPS",
    "WIND", "SPEED", "THUNDR", "WIDTH",
};
static const u8 rowCol[8] = { COLC(0, 7), COLC(4, 7), COLC(3, 7), C_ACCENT,
                              COLC(5, 7), COLC(2, 7), C_RAIN, COLC(4, 7) };
static int panelOpen = 0, panelPage = 0, selKnob = 0, dragging = 0, dragY = 0, dragVal = 0;
#define KNOB_R 14
static int knobCX(int c) { return 56 + c * 54; }
static int knobCY(int r) { return r * 48 + 18; }
static int knobAngle(int v) { return -384 + v * 768 / KNOB_MAX; }

static void drawPanel(void) {
    memset(botBuf, C_BLACK, SCR_BYTES);
    for (int r = 0; r < 4; r++) {
        if (r) for (int x = 4; x < SCR_W - 4; x += 2) gfxPix(botBuf, x, r * 48, C_TRACK);
        int R = panelPage * 4 + r;
        gfxText(botBuf, 4, knobCY(r) - 4, rowNames[R], rowCol[R]);
        if (R == 4) {   // nom du motif sous PULSE
            gfxText(botBuf, 4, knobCY(r) + 8, earthNames[synthEarthMode], synthEarthMode ? C_ACCENT : C_GRAY);
        }
        for (int c = 0; c < 4; c++) {
            int k = R * 4 + c, cx = knobCX(c), cy = knobCY(r), v = knobs[k];
            int sel = k == selKnob;
            for (int a = -384; a <= 384; a += 8)
                gfxPix(botBuf, cx + ((isin(a) * KNOB_R) >> 12), cy - ((icos(a) * KNOB_R) >> 12), C_TRACK);
            int av = knobAngle(v);
            for (int a = -384; a <= av; a += 4)
                for (int rr = KNOB_R - 1; rr <= KNOB_R; rr++)
                    gfxPix(botBuf, cx + ((isin(a) * rr) >> 12), cy - ((icos(a) * rr) >> 12), rowCol[R]);
            gfxRect(botBuf, cx + ((isin(av) * KNOB_R) >> 12) - 1, cy - ((icos(av) * KNOB_R) >> 12) - 1, 3, 3, C_WHITE);
            char num[4];
            sprintf(num, "%02d", v);
            gfxText(botBuf, cx - 8, cy - 4, num, sel ? C_WHITE : C_GRAY);
            int w = gfxTextW(knobNames[k]);
            gfxText(botBuf, cx - w / 2, cy + 18, knobNames[k], sel ? C_WHITE : C_GRAY);
            if (sel) gfxRect(botBuf, cx - w / 2, cy + 27, w, 1, rowCol[R]);
        }
    }
    // pages : 2 petits points en bas a gauche
    gfxRect(botBuf, 6, 186, 4, 2, panelPage == 0 ? C_WHITE : C_TRACK);
    gfxRect(botBuf, 12, 186, 4, 2, panelPage == 1 ? C_WHITE : C_TRACK);
}

static void panelInput(int down, int held, int rep, touchPosition *tp) {
    if (down & (KEY_R | KEY_SELECT)) {      // page suivante
        panelPage ^= 1;
        selKnob = (selKnob & 15) + panelPage * 16;
        dragging = 0;
    }
    if (rep & KEY_UP)    selKnob = panelPage * 16 + ((selKnob & 15) + 12) % 16;
    if (rep & KEY_DOWN)  selKnob = panelPage * 16 + ((selKnob & 15) + 4) % 16;
    if ((rep & KEY_LEFT) && knobs[selKnob] > 0) knobs[selKnob]--;
    if ((rep & KEY_RIGHT) && knobs[selKnob] < KNOB_MAX) knobs[selKnob]++;
    if (down & KEY_X) selKnob = panelPage * 16 + ((selKnob & 15) + 15) % 16;
    if (down & KEY_Y) selKnob = panelPage * 16 + ((selKnob & 15) + 1) % 16;
    if (down & KEY_TOUCH) {
        for (int r = 0; r < 4; r++)
            for (int c = 0; c < 4; c++) {
                int dx = tp->px - knobCX(c), dy = tp->py - knobCY(r);
                if (dx >= -22 && dx <= 22 && dy >= -20 && dy <= 28) {
                    selKnob = panelPage * 16 + r * 4 + c; dragging = 1; dragY = tp->py; dragVal = knobs[selKnob];
                }
            }
    } else if ((held & KEY_TOUCH) && dragging) {
        knobs[selKnob] = clampi(dragVal + (dragY - tp->py) / 2, 0, KNOB_MAX);
    }
    if (!(held & KEY_TOUCH)) dragging = 0;
}

// ------------------------------------------------------------ ecran du haut : vue 3D

static int camYaw = 0, camOrbit = 1;
#define CAM_PITCH 96      // ~34 degres au-dessus du sol
#define CAM_DIST 240
#define CAM_F 250
static int cYaw, sYaw, cPit, sPit, camY, camZ;

static void camSetup(void) {
    cYaw = icos(camYaw >> 4); sYaw = isin(camYaw >> 4);
    cPit = icos(CAM_PITCH); sPit = isin(CAM_PITCH);
    camY = (CAM_DIST * sPit) >> 12;
    camZ = -((CAM_DIST * cPit) >> 12);
}

// x, y : position sur le terreau (px), h : hauteur
static int project(int x, int y, int h, int *sx, int *sy) {
    int wx = x - SCR_W / 2, wz = SCR_H / 2 - y;
    int xr = (wx * cYaw - wz * sYaw) >> 12;
    int zr = (wx * sYaw + wz * cYaw) >> 12;
    int dy = h - camY, dz = zr - camZ;
    int depth = (-dy * sPit + dz * cPit) >> 12;
    if (depth < 24) return 0;
    int up = (dy * cPit + dz * sPit) >> 12;
    *sx = SCR_W / 2 + xr * CAM_F / depth;
    *sy = 112 - up * CAM_F / depth;
    return 1;
}

static void line3(int x0, int y0, int h0, int x1, int y1, int h1, u8 c) {
    int a, b, d, e;
    if (project(x0, y0, h0, &a, &b) && project(x1, y1, h1, &d, &e)) {
        if ((a < -64 && d < -64) || (a > 320 && d > 320) || (b < -64 && e < -64) || (b > 256 && e > 256)) return;
        gfxLine(topBuf, a, b, d, e, c);
    }
}

#define NDROPS 56
static int dropX[NDROPS], dropY[NDROPS], dropV[NDROPS];

static void drawTop(void) {
    memset(topBuf, C_BLACK, SCR_BYTES);
    camSetup();
    // pluie (derriere)
    int nd = knobs[K_DENSITY] * NDROPS / KNOB_MAX;
    int sp = 2 + knobs[K_SPEED] / 6;                   // vitesse de chute
    int slant = (knobs[K_WIND] / 8) + synthGust() * 6 / 255;   // vent : inclinaison + rafales
    for (int i = 0; i < nd; i++) {
        if (dropV[i] == 0) { dropX[i] = rnd(360) - 40; dropY[i] = rnd(SCR_H); dropV[i] = 3 + rnd(4); }
        dropY[i] += dropV[i] * sp / 2; dropX[i] -= dropV[i] * slant / 6;
        if (dropY[i] > SCR_H) { dropY[i] = -8; dropX[i] = rnd(360) - 40; }
        u8 c = dropV[i] > 4 ? C_RAIN : C_RAIN2;
        int l = 3 + sp;
        gfxLine(topBuf, dropX[i], dropY[i], dropX[i] - slant * l / 8, dropY[i] + l, c);
    }
    // sol : grille sombre
    for (int g = 0; g <= SCR_W; g += 32) line3(g, 0, 0, g, SCR_H, 0, C_GRID2);
    for (int g = 0; g <= SCR_H; g += 32) line3(0, g, 0, SCR_W, g, 0, C_GRID2);
    line3(0, 0, 0, SCR_W, 0, 0, C_GRID); line3(0, SCR_H, 0, SCR_W, SCR_H, 0, C_GRID);
    line3(0, 0, 0, 0, SCR_H, 0, C_GRID); line3(SCR_W, 0, 0, SCR_W, SCR_H, 0, C_GRID);
    // reseau
    int L = segLife();
    for (int s = 0; s < MAX_SEG; s++) {
        Seg *g = &segs[s];
        if (g->col < 0) continue;
        int age = frame - g->born;
        int lv = clampi(7 - age * 7 / L, 1, 7);
        line3(g->x0, g->y0, 0, g->x1, g->y1, 0, COLC(g->col, lv));
    }
    // colonnes de lumiere : une par nappe qui chante
    for (int c = 0; c < MAX_COL; c++) {
        Colony *k = &cols[c];
        if (!k->alive) continue;
        int h = 4 + (k->slot >= 0 ? synthPadLevel(k->slot) * 70 / 255 : 0);
        line3(k->x, k->y, 0, k->x, k->y, h, COLC(c, 6));
        int sx, sy;
        if (project(k->x, k->y, h, &sx, &sy)) { gfxRect(topBuf, sx - 1, sy - 1, 3, 3, C_WHITE); }
    }
    // pointes
    for (int i = 0; i < MAX_TIP; i++) {
        Tip *t = &tips[i];
        if (!t->alive) continue;
        int sx, sy;
        if (project(t->x >> 8, t->y >> 8, 0, &sx, &sy)) {
            gfxPix(topBuf, sx, sy, C_WHITE);
            gfxPix(topBuf, sx, sy - 1, COLC(t->col, 7));
        }
    }
    // lueurs des notes
    for (int i = 0; i < MAX_FLARE; i++) {
        Flare *f = &flares[i];
        if (f->life <= 0) continue;
        f->life -= 2; f->h += 2;
        int lv = clampi(f->life * 8 / 120, 1, 7);
        line3(f->x, f->y, f->h, f->x, f->y, f->h + 10, COLC(f->col, lv));
    }
    drawFruits3D();
    for (int i = 0; i < MAX_TRAIL; i++) {
        Trail *tr = &trails[i];
        if (!tr->used || tr->fade) continue;
        for (int k = tr->head; k < tr->n; k += 2) {
            int sx, sy;
            if (project(tr->x[k], tr->y[k], 1, &sx, &sy)) gfxPix(topBuf, sx, sy, C_TRAIL);
        }
    }
    // texte
    char buf[48];
    gfxText(topBuf, 4, 4, "MYCELIUM", C_GRAY);
    sprintf(buf, "%s %s", noteNames[synthRoot % 12], scales[scaleIdx].name);
    gfxText(topBuf, SCR_W - 4 - gfxTextW(buf), 4, buf, C_GRAY);
    int nc = 0, nt = 0, ns = 0;
    for (int c = 0; c < MAX_COL; c++) if (cols[c].alive) { nc++; nt += cols[c].tips; ns += cols[c].segs; }
    sprintf(buf, "COL %d  TIPS %02d  HYPHAE %04d", nc, nt, ns);
    gfxRect(topBuf, 0, SCR_H - 14, gfxTextW(buf) + 8, 14, C_BLACK);
    gfxText(topBuf, 4, SCR_H - 11, buf, C_TRACK);
    if (msgTime > 0) gfxText(topBuf, 128 - gfxTextW(msgText) / 2, 20, msgText, C_ACCENT);
    if (synthEarthMode) {
        const char *n = earthNames[synthEarthMode];
        gfxText(topBuf, SCR_W - 4 - gfxTextW(n), 14, n, synthEarthLevel() > 150 ? C_GRAY : C_TRACK);
    }
    if (camOrbit) camYaw = (camYaw + 3) & 0x3FFF;
}

// ------------------------------------------------------------ boucle principale

int main(void) {
    lcdMainOnBottom();                       // moteur principal = ecran tactile
    videoSetMode(MODE_5_2D);
    videoSetModeSub(MODE_5_2D);
    vramSetBankA(VRAM_A_MAIN_BG);
    vramSetBankC(VRAM_C_SUB_BG);
    int bgBot = bgInit(3, BgType_Bmp8, BgSize_B8_256x256, 0, 0);
    int bgTop = bgInitSub(3, BgType_Bmp8, BgSize_B8_256x256, 0, 0);
    botVram = bgGetGfxPtr(bgBot);
    topVram = bgGetGfxPtr(bgTop);
    bgUpdate();

    gfxInitTrig();
    initPalettes();
    for (int s = 0; s < MAX_SEG; s++) segs[s].col = -1;
    for (int c = 0; c < MAX_COL; c++) cols[c].slot = -1;
    synthInit();
    keysSetRepeat(18, 4);

    touchPosition tp = { 0 };
    int topReady = 0;

    while (1) {
        swiWaitForVBlank();
        gfxUpload(botBuf, botVram);
        if (topReady) { gfxUpload(topBuf, topVram); topReady = 0; }
        updatePalettes();

        frame++;
        rngState ^= frame * 2654435761u;
        scanKeys();
        int down = keysDown(), held = keysHeld(), rep = keysDownRepeat();
        if (held & KEY_TOUCH) touchRead(&tp);
        int touching = (held & KEY_TOUCH) && (tp.px > 0 || tp.py > 0);

        // L tape = potars ; L maintenu + stylet = couper (main gauche, pour les droitiers)
        static int lFrames = 0, lUsed = 0;
        if (down & KEY_L) { lFrames = 0; lUsed = 0; }
        if (held & KEY_L) lFrames++;
        if (keysUp() & KEY_L) {
            if (!lUsed && lFrames < 30) { panelOpen = !panelOpen; dragging = 0; penMode = 0; }
        }
        if (down & KEY_START) { paused = !paused; showMsg(paused ? "PAUSE" : "GROW"); }

        int guiding = 0;
        if (panelOpen) {
            if (down & KEY_B) panelOpen = 0;
            else panelInput(down, held, rep, &tp);
        } else {
            if (down & KEY_A) sow(24 + rnd(SCR_W - 48), 20 + rnd(SCR_H - 40));
            if (down & KEY_B) {   // fane la colonie la plus recente
                int last = -1;
                for (int c = 0; c < MAX_COL; c++)
                    if (cols[c].alive && cols[c].tips && (last < 0 || cols[c].born > cols[last].born)) last = c;
                if (last >= 0) { killColony(last); showMsg("WITHER"); }
            }
            if (down & KEY_SELECT) { clearAll(); memset(trails, 0, sizeof(trails)); trailCur = -1; memset(fruits, 0, sizeof(fruits)); memset(spores, 0, sizeof(spores)); fruitCur = -1; showMsg("CLEAR"); }
            if (down & KEY_X) { scaleIdx = (scaleIdx + 1) % NSCALES; showMsg(scales[scaleIdx].name); }
            if (down & KEY_Y) { camOrbit = !camOrbit; showMsg(camOrbit ? "ORBIT ON" : "ORBIT OFF"); }
            if (down & KEY_R) {   // R : caractere de la basse naturelle
                synthEarthMode = (synthEarthMode + 1) % EARTH_N;
                static char m[24]; sprintf(m, "EARTH %s", earthNames[synthEarthMode]); showMsg(m);
            }
            if ((rep & KEY_UP) && knobs[K_GROWTH] < KNOB_MAX) knobs[K_GROWTH]++;
            if ((rep & KEY_DOWN) && knobs[K_GROWTH] > 0) knobs[K_GROWTH]--;
            if (rep & (KEY_UP | KEY_DOWN)) { static char m[20]; sprintf(m, "GROWTH %02d", knobs[K_GROWTH]); showMsg(m); }
            if ((rep & KEY_LEFT) && synthRoot > 31)  synthRoot--;
            if ((rep & KEY_RIGHT) && synthRoot < 47) synthRoot++;
            if (rep & (KEY_LEFT | KEY_RIGHT)) { static char m[20]; sprintf(m, "KEY %s", noteNames[synthRoot % 12]); showMsg(m); }

            if (touching) {
                penX = tp.px; penY = clampi(tp.py, 0, SCR_H - 1);
                if (held & KEY_L) { penMode = 2; lUsed = 1; cutAt(penX, penY); }
                else {
                    if (down & KEY_TOUCH) {
                        // reseau sous le stylet : long appui = champignon, glisser = chemin de seve
                        // vide : tape = semer, glisser = chemin de seve (avec une spore au debut)
                        penMode = networkAt(penX, penY) >= 0 ? 3 : 6;
                        pressFrames = 0; pressX = penX; pressY = penY;
                    }
                    if (penMode == 3 || penMode == 6) {
                        int dx = penX - pressX, dy = penY - pressY;
                        if (dx * dx + dy * dy > 36) {                     // le stylet bouge : on dessine
                            trailCur = trailBegin(pressX, pressY, penMode == 3 ? networkAt(pressX, pressY) : -1);
                            penMode = 5;
                        } else if (penMode == 3 && ++pressFrames >= FRUIT_HOLD) {
                            int c = networkAt(pressX, pressY);
                            if (c >= 0) { startFruit(c, pressX, pressY); penMode = 4; }
                        }
                    }
                    if (penMode == 5 && trailCur >= 0) trailAdd(trailCur, penX, penY);
                    if (penMode == 4 && (fruitCur < 0 || !fruits[fruitCur].growing)) penMode = 0;
                }
            } else {
                if (penMode == 4) releaseFruit();
                if (penMode == 6) sow(pressX, pressY);
                if (penMode == 5 && trailCur >= 0) { int t = trailCur; trailCur = -1; trailLaunch(t); }
                penMode = 0;
            }
        }

        stepMycelium(guiding, penX, penY);
        stepEarth();
        stepFruits();
        stepTrails();
        stepAir();
        if (panelOpen) drawPanel(); else drawSoil();
        if (frame & 1) { drawTop(); topReady = 1; }
        synthUpdate();
    }
    return 0;
}
