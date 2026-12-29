// DS Mycelium - moteur sonore facon CS-80 (Vangelis / Blade Runner)
// Tout tourne sur les 16 canaux materiels de la DS, sans mixage logiciel :
//   ch 0, 2     : grave tenu (fondamentale, 2 oscillateurs desaccordes)
//   ch 1 / 3    : retours de l'echo (lecture des tampons de capture 0 / 1)
//   ch 4-7      : 2 voix de melodie, 2 oscillateurs desaccordes chacune
//   ch 8-12     : 3 nappes (une par colonie), 2 + 2 + 1 oscillateurs
//   ch 13       : aigus lointains (AIR)
//   ch 14-15    : bruit de pluie (gauche / droite)
#pragma once
#include <nds.h>

#define KNOB_MAX 63
#define NKNOBS 32
// 2 pages de 4 rangees de 4 potars, 0..63
enum {
    // page 1 : SYNTH
    K_ATTACK = 0, K_RELEASE, K_FILTER, K_VIBRATO,   // SOUND (K_RELEASE = potar TAIL)
    K_ECHO, K_FDBK, K_DRIFT, K_GLIDE,                // SPACE
    K_GROWTH, K_BRANCH, K_LIFE, K_MELODY,            // MYCELIUM
    K_PAD, K_LEAD, K_BASS, K_AIR,                    // MIX (AIR = aigus lointains)
    // page 2 : PULSE & RAIN
    K_RATE, K_CHAOS, K_DEPTH, K_SUB,                 // EARTH : basse naturelle
    K_BTONE, K_BREATH, K_BEAT, K_FOLLOW,             // GROUND
    K_RLEVEL, K_RTONE, K_DENSITY, K_DROPS,           // RAIN
    K_WIND, K_SPEED, K_THUNDER, K_WIDTH,             // STORM
};
extern int knobs[NKNOBS];

#define NPADS 3
#define NLEADS 2

extern int synthRoot;
// Basse naturelle : 0 OFF (grave tenu), 1 BREATH (respiration), 2 TIDE (houle), 3 RUMBLE (grondement)
enum { EARTH_OFF = 0, EARTH_BREATH, EARTH_TIDE, EARTH_RUMBLE, EARTH_N };
extern int synthEarthMode;

void synthInit(void);

// Melodie : une note lente (attaque + filtre qui s'ouvre + vibrato retarde).
//   semi : note MIDI ; vel : 0..63 ; pan : 0..127
void synthLead(int semi, int vel, int pan);

// Voix de melodie v (0..1) tenue tant qu'on l'appelle a chaque image
void synthLeadHold(int v, int semi, int vel, int pan);

// Nappe d'une colonie : la nappe glisse vers la note et le niveau demandes.
//   level 0..63 (0 = relachement)
void synthPad(int slot, int semi, int level, int pan);

// Fils tendus : courbure de hauteur d'une nappe (demi-tons, en plus de sa note)
// et tension globale 0..1 (ouvre le filtre des nappes et ajoute de la resonance)
void synthPadBend(int slot, float semis);
void synthTension(float t);

// Aigus lointains : note MIDI visee (la voix s'efface puis revient sur la nouvelle note)
void synthAir(int semi);

// Fusion de deux reseaux : le filtre des nappes s'ouvre un moment
void synthBloom(int amount);

// Basse naturelle : note visee (la basse y glisse en quelques secondes)
void synthEarthNote(int semi);

// Orage : declenche un tonnerre (aussi tire au hasard selon THUNDER)
void synthThunder(void);

// Presence globale du reseau (0..63) : le grave tenu la suit
void synthSetPresence(int p);

// A appeler une fois par image (~60 Hz)
void synthUpdate(void);

// Pour les visuels
int synthLeadLevel(int v);     // 0..255
int synthPadLevel(int slot);   // 0..255
int synthBloomLevel(void);     // 0..255
int synthEarthLevel(void);     // 0..255 (souffle / vague / grondement en cours)
int synthThunderLevel(void);   // 0..255 (eclair)
int synthGust(void);
int synthStorm(void);          // 0..255 (agitation de l'orage)           // -255..255 (vent : rafale et direction)
