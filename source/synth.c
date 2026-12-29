// DS Mycelium - moteur sonore (voir synth.h pour l'attribution des canaux)
//
// L'idee "CS-80" :
//  - chaque voix = 2 oscillateurs en dent de scie filtree, desaccordes (DRIFT)
//    et ecartes en stereo ;
//  - attaque lente, relachement long ;
//  - le filtre s'ouvre pendant l'attaque (le "souffle" cuivre de Blade Runner) ;
//  - vibrato qui n'arrive qu'apres la note ;
//  - glissando entre deux notes d'une meme voix (le ruban du CS-80) ;
//  - grande reverberation : les 2 unites de capture de la DS enregistrent la
//    sortie du mixeur, les canaux 1 et 3 la relisent avec retard -> echo
//    long qui se reinjecte (FDBK).
//
// FILTER : on ne peut pas filtrer un canal materiel, alors on recalcule la
// forme d'onde en RAM (nombre d'harmoniques + petite resonance a la coupure)
// pendant que le canal la joue.

#include "synth.h"
#include <math.h>
#include <string.h>

int knobs[NKNOBS] = {
    28, 40, 30, 30,     // ATTACK TAIL FILTER VIBRA
    44, 40, 24, 20,     // ECHO FDBK DRIFT GLIDE
    24, 30, 34, 22,     // GROWTH BRANCH LIFE MELODY
    44, 40, 36, 34,     // PAD LEAD BASS AIR
    20, 24, 40, 36,     // RATE CHAOS DEPTH SUB
    20, 30, 20, 20,     // TONE BREATH BEAT FOLLOW
    16, 30, 24, 20,     // LEVEL TONE DENSITY DROPS
    20, 30, 8, 40,      // WIND SPEED THUNDER WIDTH
};

int synthRoot = 38;
int synthEarthMode = EARTH_BREATH;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static u32 rng = 0x1234567;
static int rnd(int n) {
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return (int)(rng % (u32)n);
}

// ------------------------------------------------------------ formes d'onde

#define WAVELEN 64
#define NHARM 16
enum { W_LEAD0 = 0, W_LEAD1, W_PAD, W_BASS, W_SINE, W_AIR, NWAVES };
static s8 waves[NWAVES][WAVELEN] __attribute__((aligned(32)));
static int waveKey[NWAVES] = { -1, -1, -1, -1, -1, -1 };
static s16 sin64[WAVELEN];

// cut : coupure en quarts d'harmonique (4 = sinus .. 64 = 16 harmoniques)
// res : resonance 0..63 (bosse sur l'harmonique de coupure)
static void genWave(int w, int cut, int res) {
    int key = cut | (res << 8);
    if (key == waveKey[w]) return;
    waveKey[w] = key;
    int amp[NHARM + 1];
    int full = cut >> 2, frac = cut & 3;
    for (int n = 1; n <= NHARM; n++) {
        int a = 4096 / n;                       // dent de scie : 1/n
        if (n > full + 1) a = 0;
        else if (n == full + 1) a = a * frac / 4;
        if (n == full || (n == 1 && full == 0)) a += a * res / 40;
        amp[n] = a;
    }
    if (amp[1] == 0) amp[1] = 4096;
    int acc[WAVELEN], peak = 1;
    for (int i = 0; i < WAVELEN; i++) {
        int s = 0;
        for (int n = 1; n <= NHARM; n++)
            if (amp[n]) s += (sin64[(i * n) & (WAVELEN - 1)] * amp[n]) >> 12;
        acc[i] = s;
        if (s > peak) peak = s;
        if (-s > peak) peak = -s;
    }
    s8 *d = waves[w];
    for (int i = 0; i < WAVELEN; i++) d[i] = (s8)clampi(acc[i] * 118 / peak, -127, 127);
    DC_FlushRange(d, WAVELEN);
}

// ------------------------------------------------------------ outils

static unsigned tmrFromHz(float hz) {
    if (hz < 1.0f) hz = 1.0f;
    int t = (int)((float)SOUND_CLOCK / hz + 0.5f);
    return (unsigned)clampi(t, 32, 65535);
}
static float noteHz(float semi) { return 440.0f * exp2f((semi - 69.0f) / 12.0f); }

typedef struct { int ch, lastVol, lastTmr, lastPan; } Osc;

static void oscSet(Osc *o, float semi, float gain, int pan) {
    unsigned t = tmrFromHz(noteHz(semi) * WAVELEN);
    if ((int)t != o->lastTmr) { soundChSetTimer(o->ch, t); o->lastTmr = t; }
    int vol = clampi((int)gain, 0, 2047);
    if (vol != o->lastVol) { soundChSetVolume(o->ch, vol); o->lastVol = vol; }
    pan = clampi(pan, 0, 127);
    if (pan != o->lastPan) { soundChSetPan(o->ch, pan); o->lastPan = pan; }
}

static void oscStart(Osc *o, int wave) {
    o->lastVol = o->lastTmr = o->lastPan = -1;
    soundPreparePcm(o->ch | SOUND_START, 0, 64, tmrFromHz(noteHz(60) * WAVELEN),
                    SoundMode_Repeat, SoundFmt_Pcm8, waves[wave], 0, WAVELEN / 4);
}

// ------------------------------------------------------------ voix

typedef struct {
    Osc o[2];
    int stage;          // 0 libre, 1 attaque, 2 tenue, 3 relachement
    float env;          // 0..1
    float fenv;         // enveloppe du filtre 0..1
    float semi, target; // glissando
    float vel;          // 0..1
    int t;              // images depuis le declenchement (vibrato retarde)
    int hold;
    int pan;
    float vibPhase;
    u32 born;
} Lead;
static Lead leads[NLEADS];

typedef struct {
    Osc o[2];
    float semi, target;
    float level, want;  // 0..1
    int pan;
    float drift[2];     // derive lente de chaque oscillateur (cents)
    float bend;         // fil tendu : courbure en demi-tons
} Pad;
static Pad pads[NPADS];

static Osc airOsc;         // ch 13 : aigus lointains
static float airLv = 0, airSemi = 86, airTarget = 86, airVib = 0;
static int airFade = 0;
static Osc bass;          // ch 0 : grave tenu + ligne de basse rythmique
static Osc drum;          // ch 2 : sous-grave de la basse naturelle (octave dessous, battement)
static float bassLv = 0;
static float bassSemiCur = 0, bassSemiTarget = 0;
static float earthPh = 0, earthPeriod = 8, earthE = 0, earthRough = 0, rollEnv = 0, surfEnv = 0, earthT = 0;
static float earthLast = 0, earthNoise = 0, earthNoiseTone = 1200;
static float thunder = 0, thunderWant = 0, dropEnv = 0;
static float gustPhase = 0, gust = 0;
static int thunderAtk = 0;
static float storm = 0;          // agitation de l'orage 0..1 (fond = THUNDR, pics = tonnerre)
static float stormJit = 0;       // bruit lent qui secoue le filtre et le volume
static int presence = 0;
static float bloom = 0;   // 0..1
static float tension = 0; // fils tendus 0..1
static u32 frameNo = 0;

static int rainLastVol = -1, rainLastTmr = -1;
static int dlyLastTmr = -1, dlyLastVol = -1, lastMaster = -1;

#define DLY_LEN 8192
static s16 dlyL[DLY_LEN] __attribute__((aligned(32)));
static s16 dlyR[DLY_LEN] __attribute__((aligned(32)));

// ------------------------------------------------------------ API

void synthInit(void) {
    soundInit();      // interface ARM9 du pilote son de calico (libnds 2) : avant soundEnable !
    soundEnable();

    for (int i = 0; i < WAVELEN; i++)
        sin64[i] = (s16)(sinf(i * 6.2831853f / WAVELEN) * 4096.0f);
    genWave(W_LEAD0, 12, 20);
    genWave(W_LEAD1, 12, 20);
    genWave(W_PAD, 10, 10);
    genWave(W_BASS, 7, 0);       // presque sinus, un soupcon de 2e harmonique
    genWave(W_SINE, 4, 0);

    static const int leadCh[NLEADS][2] = { { 4, 5 }, { 6, 7 } };
    for (int v = 0; v < NLEADS; v++)
        for (int k = 0; k < 2; k++) { leads[v].o[k].ch = leadCh[v][k]; oscStart(&leads[v].o[k], W_LEAD0 + v); }
    for (int p = 0; p < NPADS; p++) {
        pads[p].semi = pads[p].target = synthRoot + 12;
        pads[p].pan = 64;
        // la 3e nappe n'a qu'un oscillateur (ch 12) : le ch 13 sert aux aigus lointains
        int no = p == NPADS - 1 ? 1 : 2;
        for (int k = 0; k < no; k++) { pads[p].o[k].ch = 8 + p * 2 + k; oscStart(&pads[p].o[k], W_PAD); }
    }
    genWave(W_AIR, 6, 4);
    airOsc.ch = 13; oscStart(&airOsc, W_AIR);
    bass.ch = 0; drum.ch = 2;
    oscStart(&bass, W_BASS);
    oscStart(&drum, W_SINE);
    bassSemiCur = bassSemiTarget = synthRoot;

    // pluie : 2 canaux de bruit
    soundPreparePsg(14 | SOUND_START, 0, 24, tmrFromHz(9000), SoundDuty_50);
    soundPreparePsg(15 | SOUND_START, 0, 104, tmrFromHz(9500), SoundDuty_50);

    // Echo : capture 0 = mixeur gauche -> relu par ch1 (a gauche),
    //        capture 1 = mixeur droit  -> relu par ch3 (a droite).
    memset(dlyL, 0, sizeof(dlyL));
    memset(dlyR, 0, sizeof(dlyR));
    DC_FlushRange(dlyL, sizeof(dlyL));
    DC_FlushRange(dlyR, sizeof(dlyR));
    unsigned dt = tmrFromHz(16000);
    soundSetMixerConfig(SoundOutSrc_Mixer, SoundOutSrc_Mixer, false, false);
    soundPrepareCap(0, SoundCapDst_Ch1Normal, SoundCapSrc_LeftMixer, true, SoundCapFmt_Pcm16,
                    dlyL, DLY_LEN / 2);
    soundPrepareCap(1, SoundCapDst_Ch3Normal, SoundCapSrc_RightMixer, true, SoundCapFmt_Pcm16,
                    dlyR, DLY_LEN / 2);
    soundPreparePcm(1, 0, 8, dt, SoundMode_Repeat, SoundFmt_Pcm16, dlyL, 0, DLY_LEN / 2);
    soundPreparePcm(3, 0, 120, dt, SoundMode_Repeat, SoundFmt_Pcm16, dlyR, 0, DLY_LEN / 2);
    soundStart(BIT(1) | BIT(3) | BIT(16) | BIT(17));
    soundSetMixerVolume(127);
}

void synthLead(int semi, int vel, int pan) {
    // voix libre, sinon la plus ancienne (elle glisse vers la nouvelle note)
    Lead *best = 0;
    for (int v = 0; v < NLEADS; v++) if (!leads[v].stage) { best = &leads[v]; break; }
    if (!best) {
        best = &leads[0];
        for (int v = 1; v < NLEADS; v++) if (leads[v].born < best->born) best = &leads[v];
    }
    Lead *l = best;
    int wasIdle = l->stage == 0 || l->env < 0.05f;
    l->target = semi;
    if (wasIdle) { l->semi = semi; l->fenv = 0; l->t = 0; l->vibPhase = 0; }
    else l->t = l->t > 30 ? 30 : l->t;    // le vibrato repart doucement apres le glissando
    l->vel = clampi(vel, 0, 63) / 63.0f;
    l->stage = 1;
    l->hold = 60 + knobs[K_RELEASE];
    l->pan = clampi(pan, 0, 127);
    l->born = frameNo;
}

// voix de melodie tenue tant qu'on l'appelle a chaque image (accord d'un champignon)
void synthLeadHold(int v, int semi, int vel, int pan) {
    if (v < 0 || v >= NLEADS) return;
    Lead *l = &leads[v];
    if (l->stage == 0 || l->stage == 3) {
        if (l->stage == 0 || l->env < 0.05f) { l->semi = semi; l->fenv = 0; l->t = 0; }
        l->stage = 1;
    }
    l->target = semi;
    l->vel = clampi(vel, 0, 63) / 63.0f;
    l->pan = clampi(pan, 0, 127);
    if (l->hold < 6) l->hold = 6;
    l->born = frameNo;
}

void synthPad(int slot, int semi, int level, int pan) {
    if (slot < 0 || slot >= NPADS) return;
    Pad *p = &pads[slot];
    if (p->level < 0.02f) p->semi = semi;   // nappe muette : on se place directement
    p->target = semi;
    p->want = clampi(level, 0, 63) / 63.0f;
    p->pan = clampi(pan, 0, 127);
}

void synthPadBend(int slot, float semis) { if (slot >= 0 && slot < NPADS) pads[slot].bend = semis; }
void synthTension(float t) { tension = clampf(t, 0, 1); }

void synthAir(int semi) {
    if ((float)semi == airTarget) return;
    airTarget = semi;
    if (airLv > 0.1f) airFade = 1; else airSemi = semi;
}

void synthBloom(int amount) { bloom = clampf(bloom + amount / 63.0f, 0, 1); }
void synthSetPresence(int p) { presence = clampi(p, 0, 63); }

int synthLeadLevel(int v) { return (int)(leads[v].env * leads[v].vel * 255); }
int synthPadLevel(int s) { return (int)(pads[s].level * 255); }
int synthBloomLevel(void) { return (int)(bloom * 255); }
int synthEarthLevel(void) { return (int)(earthE * 255); }
int synthThunderLevel(void) { return thunderAtk > 0 ? 255 : (int)(thunder * 200); }
int synthGust(void) { return (int)(gust * 255); }
int synthStorm(void) { return (int)(storm * 255); }

void synthEarthNote(int semi) { bassSemiTarget = semi; }

void synthThunder(void) {
    thunderWant = 0.6f + rnd(40) / 100.0f; thunderAtk = 4 + rnd(6);
    rollEnv = 1.0f;                                        // le tonnerre fait rouler la basse
    bloom = clampf(bloom + 0.5f, 0, 1);
}

// ------------------------------------------------------------ mise a jour

void synthUpdate(void) {
    frameNo++;
    // ---- echo / reverberation
    float rate = 32728.0f - knobs[K_ECHO] * (32728.0f - 5500.0f) / KNOB_MAX;   // 0,25 .. 1,5 s
    unsigned dt = tmrFromHz(rate);
    if ((int)dt != dlyLastTmr) { soundChSetTimer(1, dt); soundChSetTimer(3, dt); dlyLastTmr = dt; }
    // ---- orage : un niveau d'agitation qui secoue tout le son
    {
        float base = knobs[K_THUNDER] / (float)KNOB_MAX * 0.55f;
        float want = base + thunder * 0.9f;
        if (want > 1) want = 1;
        storm += (want - storm) * (want > storm ? 0.08f : 0.01f);
        stormJit += ((rnd(2001) - 1000) / 1000.0f - stormJit) * (0.15f + storm * 0.5f);
    }
    // l'echo s'emballe dans la tempete (reste sous 1 pour ne pas saturer)
    int fbVol = clampi(knobs[K_FDBK] * 1500 / KNOB_MAX + (int)(storm * 420), 0, 1880);
    if (fbVol != dlyLastVol) { soundChSetVolume(1, fbVol); soundChSetVolume(3, fbVol); dlyLastVol = fbVol; }
    if (lastMaster < 0) { soundSetMixerVolume(127); lastMaster = 127; }

    float atkSec = 0.08f + knobs[K_ATTACK] * (2.5f / KNOB_MAX);
    float relSec = 0.6f + knobs[K_RELEASE] * (7.0f / KNOB_MAX);
    float atkInc = 1.0f / (atkSec * 60.0f);
    float relMul = expf(-4.6f / (relSec * 60.0f));      // -40 dB en relSec
    float filt = knobs[K_FILTER] / (float)KNOB_MAX;
    float drift = knobs[K_DRIFT] * (22.0f / KNOB_MAX) * (1.0f + storm * 2.5f);   // ecart des 2 oscillateurs, cents
    float vibDepth = knobs[K_VIBRATO] * (30.0f / KNOB_MAX) + storm * 40.0f;

    bloom *= 0.994f;

    // ---- melodie
    for (int v = 0; v < NLEADS; v++) {
        Lead *l = &leads[v];
        switch (l->stage) {
        case 1: l->env += atkInc; if (l->env >= 1) { l->env = 1; l->stage = 2; } break;
        case 2: if (--l->hold <= 0) l->stage = 3; break;
        case 3: l->env *= relMul; if (l->env < 0.002f) { l->env = 0; l->stage = 0; } break;
        }
        // filtre : s'ouvre pendant l'attaque (plus lentement que le volume), retombe au relachement
        float fTarget = l->stage == 1 || l->stage == 2 ? 1.0f : 0.25f;
        l->fenv += (fTarget - l->fenv) * (l->stage == 3 ? 0.01f : atkInc * 0.7f);
        l->t++;
        l->semi += (l->target - l->semi) * (0.5f - knobs[K_GLIDE] * (0.48f / KNOB_MAX));   // glissando (GLIDE)
        // vibrato : rien pendant ~0,6 s, puis monte sur 1,5 s
        float vd = clampf((l->t - 36) / 90.0f, 0, 1) * vibDepth;
        l->vibPhase += 5.2f * 6.2831853f / 60.0f;
        if (l->vibPhase > 6.2831853f) l->vibPhase -= 6.2831853f;
        float vib = vd * sinf(l->vibPhase) / 100.0f;
        // forme d'onde : coupure = FILTER (base) + enveloppe, resonance douce
        int cut = 4 + (int)((10 + filt * 40) * (0.25f + 0.75f * l->fenv) * (0.5f + 0.5f * l->vel));
        genWave(W_LEAD0 + v, clampi(cut, 4, 64), 10 + (int)(filt * 30));
        float g = l->env * (0.35f + 0.65f * l->vel) * knobs[K_LEAD] * (820.0f / KNOB_MAX);
        oscSet(&l->o[0], l->semi + vib - drift / 200.0f, g, l->pan - 22);
        oscSet(&l->o[1], l->semi + vib + drift / 200.0f, g, l->pan + 22);
    }

    // ---- nappes
    int padCut = 4 + (int)(4 + filt * 22 + bloom * 26 + tension * 30 + storm * (14 + stormJit * 14));
    genWave(W_PAD, clampi(padCut, 4, 64), 8 + (int)(bloom * 40 + tension * 45));
    for (int s = 0; s < NPADS; s++) {
        Pad *p = &pads[s];
        float speed = p->want > p->level ? atkInc * 0.35f : 1.0f / (relSec * 90.0f);
        if (p->want > p->level) p->level = p->level + speed > p->want ? p->want : p->level + speed;
        else p->level = p->level - speed < p->want ? p->want : p->level - speed;
        p->semi += (p->target - p->semi) * 0.015f;     // glissement lent (~1 s)
        for (int k = 0; k < 2; k++) {
            p->drift[k] += (rnd(1001) - 500) * (0.0004f + storm * 0.004f);
            p->drift[k] *= 0.995f;
        }
        float g = p->level * knobs[K_PAD] * (430.0f / KNOB_MAX)
                * (1.0f - storm * 0.45f * (0.5f + 0.5f * sinf(gustPhase * 9.0f + s * 2.1f)) + storm * 0.25f * stormJit);
        float sm = p->semi + p->bend;
        if (s == NPADS - 1) { oscSet(&p->o[0], sm + p->drift[0] * 0.03f, g * 1.5f, p->pan); continue; }
        oscSet(&p->o[0], sm + (-drift + p->drift[0] * 3) / 100.0f, g, p->pan - 30);
        oscSet(&p->o[1], sm + (drift + p->drift[1] * 3) / 100.0f, g, p->pan + 30);
    }

    // ---- aigus lointains (AIR) : une voix tres haute, douce, qui gonfle lentement,
    // glisse d'une note a l'autre et part dans l'echo, comme au loin
    {
        float atk = 1.0f / (60.0f * 3.5f);
        if (airFade > 0) {                         // on s'efface avant de changer de note
            airLv -= 1.0f / 50.0f;
            if (airLv <= 0.05f) { airLv = 0.05f; airFade = 0; airSemi = airTarget - 0.3f; }
        } else {
            float want = clampf(presence / 40.0f, 0, 1);
            airLv += (want - airLv) * (want > airLv ? atk * 3 : 0.004f);
        }
        airSemi += (airTarget - airSemi) * 0.03f;
        airVib += 4.3f * 6.2831853f / 60.0f;
        if (airVib > 6.2831853f) airVib -= 6.2831853f;
        float shimmer = 0.75f + 0.25f * sinf(frameNo * 0.021f) * sinf(frameNo * 0.0137f + 1.0f);
        float g = airLv * shimmer * knobs[K_AIR] * (520.0f / KNOB_MAX) * (1.0f + storm * 0.3f * stormJit);
        float vib = sinf(airVib) * (0.08f + storm * 0.15f);
        int pan = 64 + (int)(sinf(frameNo * 0.006f) * 50);       // derive lente d'un cote a l'autre
        oscSet(&airOsc, airSemi + vib, g, pan);
    }

    // ---- grave tenu : suit la presence du reseau (lentement)
    float bassWant = presence / 63.0f;
    bassLv += (bassWant - bassLv) * (bassWant > bassLv ? 0.004f : 0.003f);
    // ---- basse naturelle : pas de frappe, une enveloppe lente qui imite
    // une respiration, la houle ou un grondement de terre
    {
        float chaos = knobs[K_CHAOS] / (float)KNOB_MAX;
        float depth = knobs[K_DEPTH] / (float)KNOB_MAX;
        float baseP = 13.0f - knobs[K_RATE] * (10.0f / KNOB_MAX);   // 13 .. 3 s
        float e = 1.0f;
        earthT += 1.0f / 60.0f;
        rollEnv *= 0.988f;
        switch (synthEarthMode) {
        case EARTH_BREATH: {
            // inspiration (40 %), expiration (50 %), petite pause ; chaque souffle differe
            earthPh += 1.0f / (earthPeriod * 60.0f);
            if (earthPh >= 1) {
                earthPh -= 1;
                earthPeriod = baseP * (1.0f + chaos * (rnd(1001) - 500) / 700.0f);
                if (earthPeriod < 2) earthPeriod = 2;
            }
            float ph = earthPh;
            if (ph < 0.4f) { float x = ph / 0.4f; e = x * x * (3 - 2 * x); }
            else if (ph < 0.9f) { float x = (ph - 0.4f) / 0.5f; e = 1 - x * x * (3 - 2 * x); }
            else e = 0;
            earthNoise = e * (ph < 0.4f ? 0.7f : 1.0f);              // l'expiration souffle plus
            earthNoiseTone = 500.0f + e * 1600.0f;
            break; }
        case EARTH_TIDE: {
            // houle : plusieurs vagues lentes de periodes premieres entre elles + series plus fortes
            float w = 6.2831853f / baseP;
            earthRough += ((rnd(1001) - 500) / 500.0f - earthRough) * 0.002f;
            float set = 0.75f + 0.25f * sinf(earthT * w * 0.23f) + chaos * earthRough * 0.6f;
            e = 0.5f + set * (0.30f * sinf(earthT * w) + 0.14f * sinf(earthT * w * 1.618f + 1.0f)
                              + 0.08f * sinf(earthT * w * 2.71f + 2.0f));
            e = clampf(e, 0, 1);
            if (earthLast > 0.62f && e < earthLast && surfEnv < 0.2f) surfEnv = earthLast;   // la vague deferle
            surfEnv *= 0.985f;
            earthNoise = surfEnv;
            earthNoiseTone = 1500.0f + surfEnv * 4000.0f;
            break; }
        case EARTH_RUMBLE: {
            // grondement : bruit tres lent et rugueux, roulements qui passent au loin
            earthRough += ((rnd(1001) - 500) / 500.0f - earthRough) * (0.01f + chaos * 0.05f);
            if (rnd(60000) < 20 + knobs[K_RATE] * 4) rollEnv = rollEnv > 0.5f ? rollEnv : 0.7f + rnd(30) / 100.0f;
            e = clampf(0.45f + earthRough * 0.9f + rollEnv * 0.6f, 0, 1);
            earthNoise = rollEnv * 0.8f + e * 0.2f;
            earthNoiseTone = 300.0f + e * 700.0f;
            break; }
        default:
            e = 0.5f; earthNoise = 0; break;
        }
        earthLast = e;
        earthE += (e - earthE) * 0.2f;
        e = earthE;

        // note : glisse lentement vers celle demandee (suit le reseau)
        if (synthEarthMode == EARTH_OFF) bassSemiTarget = synthRoot;
        bassSemiCur += (bassSemiTarget - bassSemiCur) * 0.006f;
        float semi = bassSemiCur - rollEnv * 0.8f;
        if (synthEarthMode == EARTH_TIDE) semi += (e - 0.5f) * 0.25f;          // la vague tire la hauteur

        // timbre : la basse s'ouvre quand elle "inspire"
        int cut = 5 + knobs[K_BTONE] / 7 + (int)(e * depth * 10);
        genWave(W_BASS, clampi(cut, 4, 40), 0);

        float mod = synthEarthMode == EARTH_OFF ? 1.0f : (1.0f - depth * 0.85f + depth * 0.85f * e);
        float g = bassLv * mod * knobs[K_BASS] * (760.0f / KNOB_MAX);
        float wob = sinf(frameNo * 0.011f) * 0.04f;
        oscSet(&bass, semi + wob - 0.05f, g, 60);

        // sous-grave : octave dessous, legerement desaccorde -> battement lent
        float f = noteHz(semi - 12);
        float beatHz = knobs[K_BEAT] * (2.5f / KNOB_MAX);
        float off = 12.0f * log2f((f + beatHz) / f);
        float sg = synthEarthMode == EARTH_OFF ? 0.0f
                 : bassLv * knobs[K_SUB] * (1000.0f / KNOB_MAX) * (synthEarthMode == EARTH_RUMBLE ? 0.4f + 0.6f * e : e * e);
        oscSet(&drum, semi - 12 + off, sg, 68);
    }

    // ---- pluie et orage (canaux de bruit 14 / 15)
    {
        // vent : rafales lentes qui font varier le niveau et balayent la stereo
        float wind = knobs[K_WIND] / (float)KNOB_MAX;
        gustPhase += 0.004f + wind * 0.012f;
        float g0 = sinf(gustPhase) * 0.6f + sinf(gustPhase * 2.7f + 1.3f) * 0.4f;
        gust = g0 * wind;
        // gouttes : petits impacts aleatoires (DENSITY = frequence, DROPS = force)
        dropEnv *= 0.55f;
        if (rnd(1000) < 4 + knobs[K_DENSITY] * 3 + (int)(storm * 200)) dropEnv = 0.3f + rnd(70) / 100.0f + storm * 0.4f;
        // tonnerre : grondement grave qui monte vite et roule longtemps
        if (thunderAtk > 0) { thunderAtk--; thunder += (thunderWant - thunder) * 0.35f; }
        else thunder *= 0.985f + rnd(10) * 0.0012f;
        if (knobs[K_THUNDER] && rnd(60000) < knobs[K_THUNDER] * knobs[K_THUNDER] / 6) synthThunder();
        float lvl = knobs[K_RLEVEL] / (float)KNOB_MAX + storm * 0.8f;
        gust = clampf(gust * (1.0f + storm * 1.5f), -1, 1);
        float breathV = earthNoise * bassLv * knobs[K_BREATH] * (330.0f / KNOB_MAX);
        float v = breathV + lvl * (130.0f + 90.0f * gust) + dropEnv * knobs[K_DROPS] * (260.0f / KNOB_MAX)
                + thunder * 420.0f;
        int vol = clampi((int)v, 0, 1200);
        float tone = 1800.0f + knobs[K_RTONE] * (12000.0f / KNOB_MAX) + bloom * 2000.0f;
        // le souffle de la basse tire le bruit vers le grave quand il domine la pluie
        float bm = breathV / (breathV + lvl * 130.0f + 1.0f);
        tone = tone * (1 - bm) + earthNoiseTone * bm;
        float hz = tone * (1.0f - 0.85f * clampf(thunder * 1.6f, 0, 1)) + rnd(500);
        unsigned t = tmrFromHz(hz);
        int w = knobs[K_WIDTH] * 64 / KNOB_MAX;
        int sweep = (int)(gust * 30);
        int panL = clampi(64 - w + sweep, 0, 127), panR = clampi(64 + w + sweep, 0, 127);
        if (vol != rainLastVol) { soundChSetVolume(14, vol); soundChSetVolume(15, vol); rainLastVol = vol; }
        if ((int)t != rainLastTmr) { soundChSetTimer(14, t); soundChSetTimer(15, t + 41); rainLastTmr = t; }
        static int lpL = -1, lpR = -1;
        if (panL != lpL) { soundChSetPan(14, panL); lpL = panL; }
        if (panR != lpR) { soundChSetPan(15, panR); lpR = panR; }
    }
}
