/* HYDRA's engine: a library of liquids (what it is: engine.h). An o2 unit: compiled at -O2, apart from the app */
#include <stdint.h>
#include "fastmath.h"
#include "engine.h"
#include "plat.h"                                /* (PLAT_POOL: the delay's lines) */

#define SR 44100.0f
#define TB 11                                    /* the sine table: 2048 points, read without interpolation */
#define TN (1u << TB)
#define TSH (32 - TB)
#define PH_HZ (4294967296.0f / SR)               /* a 32-bit phase's increment for 1 Hz */
#define BLK_MAX 256u
#define BARRIER() __asm__ volatile("" ::: "memory")
#define DEF(x, d) ((x) != 0.0f ? (x) : (d))      /* a scene's field left out: its default */

/* how a gesture's events come: */
enum {
    P_POISSON,               /* at random, at a rate */
    P_HAWKES,                /* each event makes the next more likely for a moment: crackle, bursts */
    P_FAUCET,                /* a drop tears off when its mass is full; what stays behind (a logistic map, more chaotic
                              * the faster it flows, as a real faucet) sets the next one */
    P_RELAX,                 /* pressure fills a reservoir, a gulp empties it; the bottle empties, the gulps rise */
    P_SURF,                  /* waves: a swell, a crash (the onset again), the drag back; the next at an irregular time */
};

/* the bodies: four modes each, ratios to the note and levels */
enum { B_NONE, B_GLASS, B_BOWL, B_TIN, B_BOTTLE, B_PIPE, B_WOOD, B_ICE, NBODY };
static const float BRAT[NBODY][4] = {
    {1, 2, 3, 4},         {1, 2.32f, 4.25f, 6.63f}, {1, 2.71f, 5.15f, 8.43f}, {1, 1.47f, 2.09f, 2.56f},
    {1, 3, 5, 7},         {1, 2, 3, 4},             {1, 1.58f, 2.24f, 3.1f},  {1, 2.9f, 5.2f, 7.7f},
};
static const float BLVL[NBODY][4] = {
    {1, .5f, .33f, .25f}, {1, .5f, .3f, .2f},  {1, .7f, .4f, .25f}, {1, .8f, .7f, .5f},
    {1, .3f, .15f, .08f}, {1, .5f, .33f, .25f}, {1, .6f, .4f, .2f}, {1, .6f, .4f, .3f},
};

/* a scene: one kind of liquid, its process, its events, its bed, its body, its space. Hz at the middle of the
 * keyboard; a field left out takes its default (DEF) */
typedef struct {
    uint8_t proc, body;
    float rate;                              /* events a second at full level, DENSE 50 (P_SURF: waves a second) */
    float hk_a, hk_tau;                      /* Hawkes: an event adds hk_a events/s, fading in hk_tau s */
    float foam;                              /* P_SURF: events a second while a wave drags back */
    float on_n, on_spread;                   /* the onset: events at once, spread over seconds (dense first) */
    float on_gain, on_f, on_q, on_dec;       /* the onset's own impact (gain 0: none) */
    float pb, blo, bhi, chirp, bdec, bgain;  /* bubbles: chance an event, Hz big .. small, octaves/s, decay s */
    float pi, ilo, ihi, iq, idec, igain;     /* impacts: noise through a resonator */
    float pop;                               /* a pop when a bubble breaks the surface (0: none) */
    float wlo, whi, wq, wgain;               /* the wash: its bands' Hz, Q, level */
    float c2, damp, slosh, width, sub;       /* the pool: wave speed squared, damping; the sway Hz, stereo, submerge */
    float bamt, boct, btau, rub;             /* the body: level, octaves above the note, decay s, rubbed (friction) */
    float sweep, swt;                        /* the body starts sweep octaves under the note, reaches it in ~swt s */
    float ramp;                              /* the process (and the rub) builds up over ramp s: heating */
    float tune;                              /* how far the events sit on the note's harmonics */
    float rwet, rt;                          /* the space: wet, decay s */
    float out;                               /* its level, so the scenes sit together */
} scene_t;

const char *const FAM_NAME[NFAM] = {"DROPS", "RAIN", "FLOW", "SEA", "VESSEL", "FIZZ", "THICK", "DEEP"};
const char *const MAT_NAME[NMAT] = {
    "DRIP", "CAVE", "LEAK", "SINK", "MELT", "HONEY", "SPLASH",
    "DRIZZLE", "RAIN", "STORM", "TIN ROOF", "WINDOW", "LEAVES", "PUDDLE",
    "TRICKLE", "BROOK", "RIVER", "RAPIDS", "FALLS", "FOUNTAIN", "HOSE", "DRAIN",
    "LAPPING", "SURF", "BREAKER", "PEBBLES", "TIDE", "WAKE",
    "BASIN", "BUCKET", "GLASS", "RIM", "BOTTLE", "GLUG", "FILL", "BATHTUB",
    "FIZZ", "SODA", "CHAMPAGNE", "BOIL", "KETTLE", "SIZZLE", "STEAM",
    "MUD", "LAVA", "SLIME", "OOZE",
    "DEEP", "SCUBA", "REEF", "ICE", "CRACK",
};
const uint8_t MAT_FAM[NMAT] = {
    F_DROPS, F_DROPS, F_DROPS, F_DROPS, F_DROPS, F_DROPS, F_DROPS,
    F_RAIN, F_RAIN, F_RAIN, F_RAIN, F_RAIN, F_RAIN, F_RAIN,
    F_FLOW, F_FLOW, F_FLOW, F_FLOW, F_FLOW, F_FLOW, F_FLOW, F_FLOW,
    F_SEA, F_SEA, F_SEA, F_SEA, F_SEA, F_SEA,
    F_VESSEL, F_VESSEL, F_VESSEL, F_VESSEL, F_VESSEL, F_VESSEL, F_VESSEL, F_VESSEL,
    F_FIZZ, F_FIZZ, F_FIZZ, F_FIZZ, F_FIZZ, F_FIZZ, F_FIZZ,
    F_THICK, F_THICK, F_THICK, F_THICK,
    F_DEEP, F_DEEP, F_DEEP, F_DEEP, F_DEEP,
};

static const scene_t SC[NMAT] = {
    /* ---- DROPS */
    {.proc = P_FAUCET, .rate = 5, .on_n = 1, .on_gain = .5f, .on_f = 4000, .on_q = 3, .on_dec = .004f,   /* DRIP */
     .pb = .95f, .blo = 500, .bhi = 2500, .chirp = 18, .bdec = .03f, .bgain = .5f,
     .pi = 1, .ilo = 1500, .ihi = 6000, .iq = 3, .idec = .003f, .igain = .35f,
     .wlo = 250, .whi = 1600, .wq = 12, .wgain = .05f, .damp = .01f, .slosh = .9f, .width = .5f,
     .body = B_PIPE, .bamt = .15f, .boct = 1, .btau = .15f, .tune = .25f, .rwet = .12f, .rt = 1, .out = 8.9f},
    {.proc = P_FAUCET, .rate = 1.6f, .on_n = 1,                                                        /* CAVE */
     .pb = .9f, .blo = 300, .bhi = 1400, .chirp = 10, .bdec = .07f, .bgain = .6f,
     .pi = .7f, .ilo = 900, .ihi = 3500, .iq = 5, .idec = .006f, .igain = .3f,
     .wlo = 80, .whi = 700, .wq = 3, .wgain = .02f, .c2 = .2f, .damp = .008f, .width = .9f,
     .body = B_PIPE, .bamt = .35f, .boct = 1, .btau = .5f, .tune = .45f, .rwet = .6f, .rt = 4.5f, .out = 8.93f},
    {.proc = P_FAUCET, .rate = 3.5f, .on_n = 1, .on_gain = .4f, .on_f = 3000, .on_q = 4, .on_dec = .003f, /* LEAK */
     .pb = .4f, .blo = 600, .bhi = 2500, .chirp = 15, .bdec = .02f, .bgain = .3f,
     .pi = 1, .ilo = 1800, .ihi = 6000, .iq = 3, .idec = .002f, .igain = .45f,
     .wlo = 300, .whi = 2000, .wq = 4, .wgain = .02f, .width = .4f,
     .body = B_BOWL, .bamt = .7f, .boct = 1, .btau = 1.4f, .tune = .5f, .rwet = .15f, .rt = 1.2f, .out = 3.29f},
    {.proc = P_FAUCET, .rate = 4, .on_n = 1,                                                           /* SINK */
     .pb = 1, .blo = 280, .bhi = 1300, .chirp = 14, .bdec = .05f, .bgain = .6f,
     .pi = .6f, .ilo = 1200, .ihi = 4000, .iq = 2, .idec = .003f, .igain = .25f, .pop = .15f,
     .wlo = 200, .whi = 1500, .wq = 6, .wgain = .05f, .c2 = .35f, .damp = .02f, .width = .5f,
     .body = B_GLASS, .bamt = .25f, .btau = .35f, .tune = .3f, .rwet = .3f, .rt = 1, .out = 6.45f},
    {.proc = P_POISSON, .rate = 5,                                                                     /* MELT */
     .pb = .5f, .blo = 1800, .bhi = 7000, .chirp = 22, .bdec = .01f, .bgain = .4f,
     .pi = 1, .ilo = 3500, .ihi = 10000, .iq = 4, .idec = .0015f, .igain = .35f, .width = 1,
     .body = B_ICE, .bamt = .4f, .boct = 2, .btau = .3f, .tune = .45f, .rwet = .2f, .rt = 1.6f, .out = 82.33f},
    {.proc = P_FAUCET, .rate = 1.2f, .on_n = 1,                                                        /* HONEY */
     .pb = 1, .blo = 110, .bhi = 450, .chirp = 4, .bdec = .14f, .bgain = .7f,
     .pi = .8f, .ilo = 180, .ihi = 700, .iq = 6, .idec = .03f, .igain = .4f, .pop = .3f,
     .wlo = 60, .whi = 500, .wq = 4, .wgain = .03f, .c2 = .12f, .damp = .05f, .slosh = .4f, .width = .4f, .sub = .15f,
     .body = B_WOOD, .bamt = .2f, .boct = -1, .btau = .2f, .out = 4.42f},
    {.proc = P_HAWKES, .rate = 50, .hk_a = 25, .hk_tau = .08f, .on_n = 30, .on_spread = .25f,          /* SPLASH */
     .on_gain = 1, .on_f = 1200, .on_q = .7f, .on_dec = .05f,
     .pb = .8f, .blo = 600, .bhi = 5000, .chirp = 12, .bdec = .02f, .bgain = .4f,
     .pi = .7f, .ilo = 1500, .ihi = 9000, .iq = 1.5f, .idec = .004f, .igain = .35f,
     .wlo = 250, .whi = 9000, .wq = .9f, .wgain = .5f, .c2 = .5f, .damp = .02f, .slosh = 1.5f, .width = .9f, .out = 0.35f},
    /* ---- RAIN */
    {.proc = P_POISSON, .rate = 14,                                                                    /* DRIZZLE */
     .pb = .3f, .blo = 2000, .bhi = 7000, .chirp = 20, .bdec = .008f, .bgain = .3f,
     .pi = 1, .ilo = 3000, .ihi = 11000, .iq = 1.2f, .idec = .0015f, .igain = .3f,
     .wlo = 3000, .whi = 12000, .wgain = .05f, .c2 = .45f, .slosh = 1.2f, .width = 1, .out = 3.93f},
    {.proc = P_HAWKES, .rate = 35, .hk_a = 8, .hk_tau = .15f, .on_n = 6, .on_spread = .3f,             /* RAIN */
     .on_gain = .3f, .on_f = 6000, .on_q = 1, .on_dec = .003f,
     .pb = .25f, .blo = 1200, .bhi = 6000, .chirp = 14, .bdec = .015f, .bgain = .3f,
     .pi = 1, .ilo = 2500, .ihi = 10000, .iq = 1.2f, .idec = .002f, .igain = .4f,
     .wlo = 1500, .whi = 11000, .wgain = .12f, .c2 = .45f, .slosh = 1.2f, .width = 1, .out = 3.12f},
    {.proc = P_HAWKES, .rate = 120, .hk_a = 30, .hk_tau = .2f, .on_n = 12, .on_spread = .6f,          /* STORM */
     .on_gain = 1, .on_f = 90, .on_q = .8f, .on_dec = .5f,
     .pb = .2f, .blo = 900, .bhi = 6000, .chirp = 12, .bdec = .015f, .bgain = .3f,
     .pi = 1, .ilo = 1500, .ihi = 10000, .iq = 1, .idec = .002f, .igain = .35f,
     .wlo = 150, .whi = 12000, .wq = .8f, .wgain = .35f, .c2 = .5f, .damp = .02f, .slosh = 1.4f, .width = 1,
     .rwet = .15f, .rt = 2, .out = 0.76f},
    {.proc = P_HAWKES, .rate = 30, .hk_a = 8, .hk_tau = .12f, .on_n = 4, .on_spread = .2f,            /* TIN ROOF */
     .pb = .1f, .blo = 1500, .bhi = 5000, .chirp = 15, .bdec = .01f, .bgain = .2f,
     .pi = 1, .ilo = 2000, .ihi = 7000, .iq = 3, .idec = .003f, .igain = .5f,
     .wlo = 800, .whi = 6000, .wq = 1.5f, .wgain = .08f, .width = .9f,
     .body = B_TIN, .bamt = .55f, .boct = 1, .btau = .35f, .tune = .2f, .out = 4.26f},
    {.proc = P_POISSON, .rate = 22,                                                                    /* WINDOW */
     .pb = .15f, .blo = 1500, .bhi = 5000, .chirp = 18, .bdec = .012f, .bgain = .25f,
     .pi = 1, .ilo = 3000, .ihi = 9000, .iq = 2, .idec = .001f, .igain = .4f,
     .wlo = 1500, .whi = 8000, .wq = 1.2f, .wgain = .07f, .width = .8f,
     .body = B_GLASS, .bamt = .35f, .boct = 2, .btau = .2f, .tune = .25f, .out = 9.69f},
    {.proc = P_HAWKES, .rate = 40, .hk_a = 10, .hk_tau = .1f,                                          /* LEAVES */
     .pi = 1, .ilo = 700, .ihi = 5000, .iq = .7f, .idec = .005f, .igain = .4f,
     .wlo = 1000, .whi = 8000, .wq = .9f, .wgain = .1f, .c2 = .5f, .damp = .04f, .slosh = 1.5f, .width = 1, .out = 3.81f},
    {.proc = P_POISSON, .rate = 18, .on_n = 3, .on_spread = .1f,                                       /* PUDDLE */
     .pb = .85f, .blo = 700, .bhi = 4000, .chirp = 20, .bdec = .02f, .bgain = .45f,
     .pi = .8f, .ilo = 2000, .ihi = 8000, .iq = 1.5f, .idec = .002f, .igain = .25f, .pop = .2f,
     .wlo = 400, .whi = 3000, .wq = 2, .wgain = .05f, .width = 1, .out = 11.61f},
    /* ---- FLOW */
    {.proc = P_HAWKES, .rate = 25, .hk_a = 15, .hk_tau = .1f,                                          /* TRICKLE */
     .pb = 1, .blo = 900, .bhi = 4000, .chirp = 25, .bdec = .012f, .bgain = .45f,
     .wlo = 600, .whi = 4000, .wq = 3, .wgain = .06f, .c2 = .4f, .width = .6f, .tune = .2f, .out = 11.63f},
    {.proc = P_HAWKES, .rate = 60, .hk_a = 20, .hk_tau = .08f,                                         /* BROOK */
     .pb = .9f, .blo = 350, .bhi = 2800, .chirp = 18, .bdec = .02f, .bgain = .4f,
     .pi = .2f, .ilo = 800, .ihi = 4000, .iq = 1.5f, .idec = .003f, .igain = .2f,
     .wlo = 300, .whi = 5000, .wq = 2, .wgain = .15f, .c2 = .4f, .damp = .02f, .width = .9f, .tune = .25f, .out = 3.97f},
    {.proc = P_POISSON, .rate = 70,                                                                    /* RIVER */
     .pb = .8f, .blo = 150, .bhi = 1200, .chirp = 8, .bdec = .04f, .bgain = .35f,
     .pi = .3f, .ilo = 300, .ihi = 2500, .iq = 1, .idec = .006f, .igain = .2f,
     .wlo = 80, .whi = 3000, .wq = 1.2f, .wgain = .35f, .c2 = .2f, .damp = .015f, .slosh = .3f, .width = 1,
     .rwet = .1f, .rt = 2, .out = 2.6f},
    {.proc = P_HAWKES, .rate = 150, .hk_a = 40, .hk_tau = .06f,                                        /* RAPIDS */
     .pb = .6f, .blo = 200, .bhi = 2500, .chirp = 12, .bdec = .015f, .bgain = .35f,
     .pi = .5f, .ilo = 500, .ihi = 6000, .iq = .8f, .idec = .004f, .igain = .3f,
     .wlo = 150, .whi = 9000, .wq = .8f, .wgain = .45f, .c2 = .5f, .damp = .02f, .width = 1, .out = 0.65f},
    {.proc = P_POISSON, .rate = 200, .on_gain = .6f, .on_f = 70, .on_q = .7f, .on_dec = .8f,          /* FALLS */
     .pb = .3f, .blo = 1000, .bhi = 6000, .chirp = 15, .bdec = .01f, .bgain = .25f,
     .pi = .8f, .ilo = 300, .ihi = 9000, .iq = .6f, .idec = .004f, .igain = .3f,
     .wlo = 40, .whi = 12000, .wq = .7f, .wgain = .7f, .c2 = .5f, .damp = .01f, .slosh = .7f, .width = 1,
     .rwet = .3f, .rt = 2.5f, .out = 0.69f},
    {.proc = P_HAWKES, .rate = 80, .hk_a = 15, .hk_tau = .1f,                                          /* FOUNTAIN */
     .pb = .5f, .blo = 1000, .bhi = 5000, .chirp = 18, .bdec = .012f, .bgain = .3f,
     .pi = 1, .ilo = 1500, .ihi = 9000, .iq = 1.5f, .idec = .002f, .igain = .3f,
     .wlo = 1500, .whi = 9000, .wgain = .2f, .width = 1, .rwet = .2f, .rt = 1.8f, .out = 1.85f},
    {.proc = P_POISSON, .rate = 40,                                                                    /* HOSE */
     .pi = 1, .ilo = 2000, .ihi = 8000, .iq = 1, .idec = .0015f, .igain = .25f,
     .wlo = 1500, .whi = 12000, .wq = .9f, .wgain = .6f, .c2 = .5f, .damp = .05f, .slosh = 2, .width = .5f, .out = 0.87f},
    {.proc = P_RELAX, .rate = 8, .on_n = 1,                                                            /* DRAIN */
     .pb = 1, .blo = 90, .bhi = 450, .chirp = 6, .bdec = .08f, .bgain = .6f,
     .pi = .4f, .ilo = 200, .ihi = 900, .iq = 3, .idec = .02f, .igain = .3f,
     .wlo = 100, .whi = 900, .wq = 4, .wgain = .1f, .c2 = .2f, .slosh = .6f, .width = .5f,
     .body = B_PIPE, .bamt = .5f, .btau = .3f, .sweep = -1, .swt = 4, .tune = .3f, .out = 4.19f},
    /* ---- SEA */
    {.proc = P_SURF, .rate = .45f, .foam = 10, .on_n = 6, .on_spread = .35f,                          /* LAPPING */
     .pb = .6f, .blo = 300, .bhi = 2500, .chirp = 12, .bdec = .03f, .bgain = .4f,
     .pi = .5f, .ilo = 400, .ihi = 3000, .iq = 1, .idec = .005f, .igain = .3f,
     .wlo = 200, .whi = 3000, .wq = 1.5f, .wgain = .3f, .c2 = .2f, .damp = .02f, .slosh = .4f, .width = 1, .out = 3.57f},
    {.proc = P_SURF, .rate = .14f, .foam = 50, .on_n = 25, .on_spread = 1,                            /* SURF */
     .on_gain = .5f, .on_f = 120, .on_q = .8f, .on_dec = .4f,
     .pb = .4f, .blo = 1500, .bhi = 8000, .chirp = 15, .bdec = .01f, .bgain = .25f,
     .pi = .7f, .ilo = 300, .ihi = 9000, .iq = .7f, .idec = .004f, .igain = .3f,
     .wlo = 60, .whi = 10000, .wq = .8f, .wgain = .8f, .damp = .01f, .slosh = .25f, .width = 1,
     .rwet = .15f, .rt = 2.5f, .out = 0.86f},
    {.proc = P_SURF, .rate = .09f, .foam = 70, .on_n = 40, .on_spread = .8f,                          /* BREAKER */
     .on_gain = 1, .on_f = 80, .on_q = 1, .on_dec = .6f,
     .pb = .3f, .blo = 800, .bhi = 7000, .chirp = 12, .bdec = .012f, .bgain = .3f,
     .pi = .8f, .ilo = 150, .ihi = 6000, .iq = .7f, .idec = .006f, .igain = .45f,
     .wlo = 40, .whi = 11000, .wq = .7f, .wgain = 1, .damp = .01f, .slosh = .2f, .width = 1,
     .rwet = .2f, .rt = 3, .out = 0.27f},
    {.proc = P_SURF, .rate = .12f, .foam = 120, .on_n = 20, .on_spread = .6f,                         /* PEBBLES */
     .pb = .1f, .blo = 1000, .bhi = 4000, .chirp = 10, .bdec = .01f, .bgain = .2f,
     .pi = 1, .ilo = 2000, .ihi = 9000, .iq = 4, .idec = .0015f, .igain = .45f,
     .wlo = 500, .whi = 9000, .wgain = .35f, .damp = .01f, .slosh = .3f, .width = 1, .out = 1.2f},
    {.proc = P_SURF, .rate = .05f, .foam = 15, .on_n = 8, .on_spread = 2.5f,                          /* TIDE */
     .pb = .7f, .blo = 200, .bhi = 1500, .chirp = 8, .bdec = .05f, .bgain = .35f,
     .wlo = 50, .whi = 2500, .wgain = .9f, .c2 = .15f, .damp = .008f, .slosh = .1f, .width = 1,
     .rwet = .3f, .rt = 3, .out = 0.78f},
    {.proc = P_POISSON, .rate = 6, .on_n = 4, .on_spread = .4f,                                        /* WAKE */
     .pb = .8f, .blo = 150, .bhi = 1000, .chirp = 8, .bdec = .05f, .bgain = .4f,
     .wlo = 100, .whi = 2000, .wq = 2, .wgain = .5f, .c2 = .1f, .damp = .005f, .slosh = .5f, .width = 1, .out = 2.41f},
    /* ---- VESSEL */
    {.proc = P_POISSON, .rate = 4, .on_n = 2, .on_spread = .1f,                                        /* BASIN */
     .on_gain = .8f, .on_f = 1500, .on_q = 1, .on_dec = .006f,
     .pb = .5f, .blo = 300, .bhi = 1500, .chirp = 10, .bdec = .04f, .bgain = .3f,
     .pi = .6f, .ilo = 1500, .ihi = 5000, .iq = 2, .idec = .003f, .igain = .3f,
     .wlo = 150, .whi = 1200, .wq = 3, .wgain = .08f, .damp = .015f, .slosh = .8f, .width = .7f,
     .body = B_BOWL, .bamt = 1, .boct = 1, .btau = 2.5f, .tune = .4f, .rwet = .15f, .rt = 1.2f, .out = 2.95f},
    {.proc = P_POISSON, .rate = 6, .on_n = 3, .on_spread = .15f,                                       /* BUCKET */
     .on_gain = .7f, .on_f = 300, .on_q = 1.5f, .on_dec = .02f,
     .pb = .8f, .blo = 150, .bhi = 800, .chirp = 7, .bdec = .06f, .bgain = .45f,
     .wlo = 80, .whi = 1500, .wq = 2, .wgain = .25f, .damp = .02f, .slosh = 1.2f, .width = .9f,
     .body = B_WOOD, .bamt = .5f, .btau = .25f, .out = 2.14f},
    {.proc = P_POISSON, .rate = 5, .on_n = 1, .on_gain = .5f, .on_f = 5000, .on_q = 3, .on_dec = .002f, /* GLASS */
     .pb = .6f, .blo = 800, .bhi = 3000, .chirp = 14, .bdec = .02f, .bgain = .3f,
     .pi = .8f, .ilo = 3000, .ihi = 9000, .iq = 2, .idec = .001f, .igain = .4f,
     .wlo = 600, .whi = 3000, .wq = 4, .wgain = .03f, .width = .5f,
     .body = B_GLASS, .bamt = 1, .boct = 2, .btau = 1.4f, .tune = .5f, .rwet = .12f, .rt = 1.2f, .out = 5.37f},
    {.proc = P_POISSON, .rate = 1,                                                                     /* RIM */
     .pi = 1, .ilo = 2000, .ihi = 4000, .iq = 1, .idec = .004f, .igain = .2f, .width = .3f,
     .body = B_GLASS, .bamt = 1.2f, .boct = 2, .btau = 2.5f, .rub = .6f, .ramp = .5f, .tune = .6f,
     .rwet = .25f, .rt = 2, .out = 40.47f},
    {.proc = P_HAWKES, .rate = 15, .hk_a = 6, .hk_tau = .1f,                                           /* BOTTLE */
     .pb = .9f, .blo = 300, .bhi = 1500, .chirp = 10, .bdec = .03f, .bgain = .4f,
     .wlo = 200, .whi = 1500, .wq = 4, .wgain = .1f, .c2 = .35f, .slosh = 1.2f, .width = .5f,
     .body = B_BOTTLE, .bamt = .7f, .btau = .5f, .rub = .15f, .tune = .3f, .out = 1.34f},
    {.proc = P_RELAX, .rate = 6, .on_n = 1, .on_gain = .6f, .on_f = 300, .on_q = 5, .on_dec = .07f,   /* GLUG */
     .pb = 1, .blo = 180, .bhi = 700, .chirp = 5, .bdec = .08f, .bgain = .7f,
     .pi = .9f, .ilo = 150, .ihi = 600, .iq = 6, .idec = .06f, .igain = .6f,
     .wlo = 120, .whi = 900, .wq = 5, .wgain = .08f, .c2 = .2f, .damp = .02f, .slosh = .6f, .width = .5f,
     .body = B_BOTTLE, .bamt = .4f, .btau = .25f, .tune = .2f, .out = 1.45f},
    {.proc = P_HAWKES, .rate = 50, .hk_a = 15, .hk_tau = .1f,                                          /* FILL */
     .pb = .9f, .blo = 600, .bhi = 3500, .chirp = 20, .bdec = .015f, .bgain = .35f,
     .wlo = 400, .whi = 5000, .wq = 2, .wgain = .2f, .c2 = .4f, .width = .4f,
     .body = B_PIPE, .bamt = .9f, .boct = 1, .btau = .15f, .rub = .35f, .sweep = 1.6f, .swt = 2.5f, .tune = .3f,
     .out = 2.22f},
    {.proc = P_POISSON, .rate = 3, .on_n = 2, .on_spread = .3f,                                        /* BATHTUB */
     .pb = .9f, .blo = 80, .bhi = 500, .chirp = 5, .bdec = .1f, .bgain = .5f,
     .wlo = 60, .whi = 1500, .wq = 2, .wgain = .4f, .c2 = .25f, .damp = .01f, .slosh = .35f, .width = 1,
     .body = B_WOOD, .bamt = .3f, .boct = -1, .btau = .4f, .rwet = .35f, .rt = 1, .out = 1.99f},
    /* ---- FIZZ */
    {.proc = P_HAWKES, .rate = 90, .hk_a = 40, .hk_tau = .05f, .on_n = 25, .on_spread = .15f,         /* FIZZ */
     .pb = 1, .blo = 2500, .bhi = 11000, .chirp = 30, .bdec = .006f, .bgain = .3f,
     .pi = .35f, .ilo = 5000, .ihi = 12000, .iq = 2, .idec = .001f, .igain = .3f,
     .wlo = 4000, .whi = 14000, .wgain = .05f, .c2 = .45f, .damp = .05f, .slosh = 2, .width = 1, .out = 4.32f},
    {.proc = P_HAWKES, .rate = 110, .hk_a = 40, .hk_tau = .05f, .on_n = 20, .on_spread = .1f,         /* SODA */
     .on_gain = 1, .on_f = 3500, .on_q = .6f, .on_dec = .08f,
     .pb = 1, .blo = 3000, .bhi = 12000, .chirp = 30, .bdec = .005f, .bgain = .3f,
     .wlo = 3000, .whi = 14000, .wq = .8f, .wgain = .2f, .c2 = .45f, .damp = .05f, .slosh = 2, .width = 1, .out = 0.95f},
    {.proc = P_HAWKES, .rate = 60, .hk_a = 10, .hk_tau = .08f,                                         /* CHAMPAGNE */
     .pb = 1, .blo = 2500, .bhi = 9000, .chirp = 20, .bdec = .008f, .bgain = .35f,
     .wlo = 5000, .whi = 14000, .wgain = .03f, .width = .8f,
     .body = B_GLASS, .bamt = .25f, .boct = 2, .btau = .6f, .tune = .7f, .out = 7.22f},
    {.proc = P_HAWKES, .rate = 40, .hk_a = 25, .hk_tau = .15f, .ramp = 3,                             /* BOIL */
     .pb = 1, .blo = 150, .bhi = 1500, .chirp = 6, .bdec = .04f, .bgain = .55f, .pop = .4f,
     .wlo = 100, .whi = 2000, .wq = 1.5f, .wgain = .25f, .c2 = .4f, .slosh = 1.5f, .width = .8f,
     .body = B_BOWL, .bamt = .2f, .btau = .3f, .out = 1.47f},
    {.proc = P_HAWKES, .rate = 30, .hk_a = 15, .hk_tau = .1f, .ramp = 5,                              /* KETTLE */
     .pb = 1, .blo = 300, .bhi = 3000, .chirp = 12, .bdec = .02f, .bgain = .4f,
     .wlo = 1000, .whi = 8000, .wgain = .2f, .width = .6f,
     .body = B_PIPE, .bamt = .6f, .boct = 2, .btau = 1, .rub = .8f, .tune = .3f, .out = 1.52f},
    {.proc = P_HAWKES, .rate = 150, .hk_a = 60, .hk_tau = .04f,                                        /* SIZZLE */
     .on_gain = .7f, .on_f = 5000, .on_q = .5f, .on_dec = .15f,
     .pi = 1, .ilo = 3000, .ihi = 12000, .iq = .8f, .idec = .0008f, .igain = .45f,
     .wlo = 3000, .whi = 13000, .wq = .7f, .wgain = .25f, .c2 = .45f, .damp = .05f, .slosh = 2, .width = 1, .out = 0.57f},
    {.proc = P_POISSON, .rate = 10,                                                                    /* STEAM */
     .pi = 1, .ilo = 4000, .ihi = 12000, .iq = 1, .idec = .001f, .igain = .2f,
     .wlo = 2000, .whi = 14000, .wq = .6f, .wgain = .9f, .c2 = .4f, .width = .8f, .rwet = .1f, .rt = 1.5f, .out = 0.43f},
    /* ---- THICK */
    {.proc = P_POISSON, .rate = 3.5f, .on_n = 2, .on_spread = .4f,                                     /* MUD */
     .on_gain = .5f, .on_f = 500, .on_q = 8, .on_dec = .03f,
     .pb = 1, .blo = 70, .bhi = 350, .chirp = 2.5f, .bdec = .15f, .bgain = .8f,
     .pi = .4f, .ilo = 300, .ihi = 1200, .iq = 10, .idec = .02f, .igain = .4f, .pop = .35f,
     .wlo = 60, .whi = 450, .wq = 3, .wgain = .1f, .c2 = .08f, .damp = .06f, .slosh = .35f, .width = .6f, .out = 10.23f},
    {.proc = P_POISSON, .rate = 1.5f, .on_n = 1,                                                       /* LAVA */
     .pb = 1, .blo = 40, .bhi = 180, .chirp = 2, .bdec = .3f, .bgain = 1, .pop = .6f,
     .pi = .3f, .ilo = 100, .ihi = 400, .iq = 4, .idec = .05f, .igain = .4f,
     .wlo = 30, .whi = 300, .wq = 2, .wgain = .1f, .c2 = .06f, .damp = .08f, .slosh = .25f, .width = .6f, .sub = .3f,
     .rwet = .15f, .rt = 2, .out = 13.95f},
    {.proc = P_HAWKES, .rate = 8, .hk_a = 6, .hk_tau = .1f, .on_n = 2, .on_spread = .1f,              /* SLIME */
     .pb = .8f, .blo = 200, .bhi = 900, .chirp = 10, .bdec = .03f, .bgain = .5f,
     .pi = .8f, .ilo = 300, .ihi = 1500, .iq = 8, .idec = .02f, .igain = .5f, .pop = .3f,
     .wlo = 200, .whi = 1200, .wq = 5, .wgain = .06f, .c2 = .1f, .damp = .06f, .slosh = .5f, .width = .6f, .out = 15.08f},
    {.proc = P_RELAX, .rate = 3, .on_n = 1,                                                            /* OOZE */
     .pb = 1, .blo = 60, .bhi = 250, .chirp = 3, .bdec = .2f, .bgain = .8f,
     .pi = .5f, .ilo = 120, .ihi = 500, .iq = 6, .idec = .05f, .igain = .4f,
     .wlo = 40, .whi = 400, .wq = 3, .wgain = .08f, .c2 = .06f, .damp = .07f, .slosh = .3f, .width = .5f, .sub = .2f,
     .body = B_PIPE, .bamt = .4f, .boct = -1, .btau = .5f, .tune = .3f, .out = 1.19f},
    /* ---- DEEP */
    {.proc = P_POISSON, .rate = 7, .on_n = 4, .on_spread = 1,                                          /* DEEP */
     .on_gain = .4f, .on_f = 150, .on_q = 1, .on_dec = .2f,
     .pb = 1, .blo = 150, .bhi = 1500, .chirp = 4, .bdec = .06f, .bgain = .45f,
     .pi = .15f, .ilo = 80, .ihi = 400, .iq = 2, .idec = .08f, .igain = .4f,
     .wlo = 40, .whi = 600, .wq = 1.8f, .wgain = .45f, .c2 = .05f, .damp = .004f, .slosh = .2f, .width = 1, .sub = .45f,
     .out = 3.55f},
    {.proc = P_HAWKES, .rate = 3, .hk_a = 40, .hk_tau = .25f, .on_n = 15, .on_spread = .5f,           /* SCUBA */
     .pb = 1, .blo = 100, .bhi = 1200, .chirp = 6, .bdec = .05f, .bgain = .45f,
     .wlo = 60, .whi = 800, .wq = 2, .wgain = .2f, .c2 = .1f, .damp = .01f, .slosh = .3f, .width = 1, .sub = .45f,
     .rwet = .2f, .rt = 2, .out = 3.69f},
    {.proc = P_HAWKES, .rate = 60, .hk_a = 5, .hk_tau = .05f,                                          /* REEF */
     .pi = 1, .ilo = 2000, .ihi = 9000, .iq = .6f, .idec = .0005f, .igain = .6f,
     .wlo = 50, .whi = 600, .wq = 1.5f, .wgain = .15f, .width = 1, .sub = .15f, .rwet = .3f, .rt = 2, .out = 9.38f},
    {.proc = P_POISSON, .rate = 3, .on_n = 2, .on_spread = .15f,                                       /* ICE */
     .on_gain = .6f, .on_f = 4500, .on_q = 4, .on_dec = .01f,
     .pb = .3f, .blo = 800, .bhi = 3000, .chirp = 12, .bdec = .02f, .bgain = .25f,
     .pi = .9f, .ilo = 2500, .ihi = 7000, .iq = 6, .idec = .01f, .igain = .5f,
     .wlo = 300, .whi = 2000, .wq = 3, .wgain = .02f, .width = .5f,
     .body = B_GLASS, .bamt = .8f, .boct = 2, .btau = .9f, .tune = .5f, .rwet = .1f, .rt = 1, .out = 7.18f},
    {.proc = P_POISSON, .rate = 1.2f, .on_n = 1,                                                       /* CRACK */
     .pb = 1, .blo = 1500, .bhi = 7000, .chirp = -45, .bdec = .08f, .bgain = .6f,
     .pi = .6f, .ilo = 70, .ihi = 250, .iq = 1, .idec = .1f, .igain = .5f,
     .wlo = 100, .whi = 800, .wq = 2, .wgain = .02f, .width = 1, .rwet = .5f, .rt = 3.5f, .out = 8.22f},
};

typedef struct {
    int8_t note;             /* -1: free */
    uint8_t held, stage;     /* the envelope's stage: 0 attack, 1 decay to sustain, 2 release */
    float vel, g, act;       /* the envelope; the level that drives the process (velocity, envelope, pressure) */
    float fsc, f0, pl, pr;   /* the body's size as a free factor; the note's Hz; where it sits in the stereo */
    float t, wl, pv;         /* seconds since it started; its share of the wash (the waves); its pressure */
    float lam, x, m, lvl;    /* the processes' states: Hawkes intensity, faucet map, mass or pressure, level */
    uint32_t seed;           /* the key's own draws: CHAOS 0 replays them */
    uint32_t wait;           /* samples before it starts (a note on time, inside a coming block) */
    int32_t offw;            /* samples before its release (-1: none waiting) */
    float y1[4], y2[4], bc[4], br[4], bg[4], rub;   /* the body's modes */
} voice_t;

typedef struct {
    uint32_t ph, wait;       /* wait: samples before it starts */
    float inc, chirp, glide, amp, amp0, dec, gl, gr, x;   /* amp0 0: free */
    uint8_t v;               /* the voice it belongs to */
} bub_t;

typedef struct {
    uint32_t wait;
    float env, env0, dec, a1, a2, a3, k, c1, c2, gl, gr, x;   /* env0 0: free */
    uint8_t v;
} imp_t;

static float SIN[TN];
static voice_t V[NV];
static bub_t B[NBUB];
static imp_t I[NIMP];
static float H[NP], HV[NP], HE[NP];              /* the pool: height, velocity, height with the slosh */
static float S, SV;                              /* the slosh: the container's tilt and its speed */
static float WF = 1.0f, WF0 = 220.0f, WA;        /* the wash: size factor and note (gliding to the last gesture's), level */
static float wc1[NP], wc2[NP], wgl[NP], wgr[NP]; /* the wash's bands: states, gains */
static float fl[2], fb[2];                       /* the underwater filter's states */
static eng_params_t P;
static float OG = 1.0f;                          /* the scene's level now (glides on a change) */
static float VS = 1.0f, CH = 0.5f, TU, BA, DE;   /* VISC as a time factor 0.25 .. 4; CHAOS; TUNE; TONE; density */
static float GB = 1.0f, GI = 1.0f, BT = 1.0f;    /* the mix: bubbles, impacts (drops); BODY as the ring's time factor */
static float DRP = 1.0f, TG = 1.0f, TW = 1.0f;   /* MOTION: the drift's pitch factor; the tide's level, its wash */
static uint32_t rng = 0x9E3779B9u;
volatile float eng_pour[128], eng_pour_all;
volatile eng_view_t eng_view;

/* the space: four delay lines (16-bit, 1/4096 a step), a Householder mix, a damping low-pass in each */
#define RV_SC 8192.0f
static const uint16_t RV_LEN[4] = {1031, 1327, 1523, 1801};
static int16_t rv0[1031], rv1[1327], rv2[1523], rv3[1801];
static int16_t *const RV[4] = {rv0, rv1, rv2, rv3};
static uint16_t rvi[4];
static float rvl[4];

static inline uint32_t xs(uint32_t *s)
{
    uint32_t r = *s;
    r ^= r << 13;
    r ^= r >> 17;
    r ^= r << 5;
    return *s = r;
}
static inline float frand(void) { return (float)(xs(&rng) >> 8) * (1.0f / 16777216.0f); }   /* 0 .. 1 */
/* a gesture's draw: its key's own sequence, or (as often as CHAOS says) free chance; uniform either way */
static inline float vr(voice_t *v)
{
    float a = (float)(xs(&v->seed) >> 8) * (1.0f / 16777216.0f);
    return frand() < CH ? frand() : a;
}
/* a knob around a scene's own value: 50 the scene's, 0 none, 100 twice it plus `more` */
static inline float around(float own, uint8_t k, float more)
{
    float f = (float)k / 50.0f;
    return own * f + fm_maxf(0.0f, f - 1.0f) * more;
}

/* TUNE: a frequency pulled toward the nearest of the note's harmonics (and octaves under it), in log2. CHROM: the
 * consonant ones; a scale: those whose pitch, from the note, is in it (the minor's has the 7th and the 19th) */
#define NHT 28
static float LHT[NSCALE][NHT];
static uint8_t NLHT[NSCALE];
static void snap_init(void)
{
    static const float CONS[] = {.25f, .5f, 1, 2, 3, 4, 5, 6, 8, 10, 12, 16, 20, 24, 32, 40, 48, 64};
    static const uint16_t MASK[NSCALE] = {0, 0xAB5, 0x5AD, 0x295};   /* the pitch classes, bit 0 the note's */
    uint32_t sc, h, n;
    for (h = 0; h < sizeof CONS / sizeof CONS[0]; h++)
        LHT[SCALE_CHROM][h] = fm_log2f(CONS[h]);
    NLHT[SCALE_CHROM] = (uint8_t)h;
    for (sc = 1; sc < NSCALE; sc++) {
        LHT[sc][0] = -2.0f;
        LHT[sc][1] = -1.0f;
        for (n = 2, h = 1; h <= 64u && n < NHT; h++) {
            float l = fm_log2f((float)h);
            if (MASK[sc] >> ((uint32_t)(l * 12.0f + 0.5f) % 12u) & 1u)
                LHT[sc][n++] = l;
        }
        NLHT[sc] = (uint8_t)n;
    }
}

static float snap(float f, float f0, float tune)
{
    const float *ht = LHT[P.scale < NSCALE ? P.scale : 0];
    float lk = fm_log2f(f / f0), best = ht[0], d = 1e9f;
    uint32_t i, nh = NLHT[P.scale < NSCALE ? P.scale : 0];
    if (tune < 0.01f)
        return f;
    for (i = 0; i < nh; i++) {
        float e = fm_fabsf(lk - ht[i]);
        if (e < d) {
            d = e;
            best = ht[i];
        }
    }
    return f * fm_exp2f((best - lk) * tune);
}

void eng_init(void)
{
    uint32_t i;
    for (i = 0; i < TN; i++)
        SIN[i] = fm_sinf((float)i * (6.2831853f / (float)TN));
    for (i = 0; i < NV; i++)
        V[i].note = -1;
    snap_init();
}

/* ------------------------------------------------------------------ the queue --- */
enum { EV_ON, EV_OFF, EV_TILT, EV_PANIC };
static struct { uint8_t t; int8_t note; float f; } Q[32];
static volatile uint32_t qh, qt;

static void post(uint8_t t, int note, float f)
{
    uint32_t h = qh;
    if (h - qt >= 32u)
        return;
    Q[h & 31u].t = t;
    Q[h & 31u].note = (int8_t)note;
    Q[h & 31u].f = f;
    BARRIER();
    qh = h + 1u;
}
void eng_post_on(int note, float vel) { post(EV_ON, note, vel); }
void eng_post_off(int note) { post(EV_OFF, note, 0.0f); }
void eng_post_tilt(float d) { post(EV_TILT, 0, d); }
void eng_post_panic(void) { post(EV_PANIC, 0, 0.0f); }

/* ------------------------------------------------------------------ the events --- */
static void pan(float p, float *gl, float *gr)
{
    p = fm_clampf(p, -1.0f, 1.0f);
    *gl = fm_sqrtf(0.5f * (1.0f - p));
    *gr = fm_sqrtf(0.5f * (1.0f + p));
}

static void bubble(uint8_t v, float f, float chirp, float tau, float amp, float p, uint32_t wait)
{
    bub_t *b = 0;
    uint32_t i;
    for (i = 0; i < NBUB && !b; i++)
        if (B[i].amp0 == 0.0f)
            b = &B[i];
    if (!b || f < 30.0f)
        return;                                  /* (all ringing: one less, no cut) */
    while (f > 12000.0f)
        f *= 0.5f;
    b->v = v;
    b->ph = 0;                                   /* (sine from 0: no click) */
    b->wait = wait;
    b->inc = f * PH_HZ;
    b->chirp = fm_exp2f(chirp / SR);
    b->glide = fm_expf(-256.0f / (tau * 1.2f * SR));   /* the rise slows as it rings (Minnaert) */
    b->dec = fm_expf(-1.0f / (tau * SR));
    b->amp = b->amp0 = amp;
    pan(p, &b->gl, &b->gr);
    b->x = fm_clampf(p, -1.0f, 1.0f);
}

static void impact(uint8_t v, float f, float q, float tau, float amp, float p, uint32_t wait)
{
    imp_t *m = 0;
    float g;
    uint32_t i;
    for (i = 0; i < NIMP && !m; i++)
        if (I[i].env0 == 0.0f)
            m = &I[i];
    if (!m)
        return;
    f = fm_clampf(f, 40.0f, 16000.0f);
    g = fm_tanf(3.14159265f * f / SR);
    m->v = v;
    m->k = 1.0f / fm_maxf(q, 0.3f);
    m->a1 = 1.0f / (1.0f + g * (g + m->k));
    m->a2 = g * m->a1;
    m->a3 = g * m->a2;
    m->c1 = m->c2 = 0.0f;
    m->wait = wait;
    m->env = m->env0 = amp;
    m->dec = fm_expf(-1.0f / (tau * SR));
    pan(p, &m->gl, &m->gr);
    m->x = fm_clampf(p, -1.0f, 1.0f);
}

/* one event of a gesture: a size from a power law (many small, few big), a bubble, an impact, a pop; and the push it
 * gives the pool (big ones low in the bands) and the container */
static void event(voice_t *v, const scene_t *s, float big, uint32_t wait, float fmul)
{
    uint8_t vi = (uint8_t)(v - V);
    float sz = fm_powf(vr(v), 2.2f), amp, p, f, tau;
    int c;
    if (sz < big)
        sz = big;
    amp = (0.3f + 0.7f * sz) * (0.4f + 0.6f * v->vel);
    p = (vr(v) * 2.0f - 1.0f) * DEF(s->width, 0.8f) + S * 0.5f;
    if (vr(v) < s->pb) {
        f = snap(v->fsc * fmul * DRP * s->bhi * fm_powf(s->blo / s->bhi, sz), v->f0, TU);
        tau = s->bdec * (0.5f + sz) * fm_sqrtf(VS);
        if (GB > 0.001f)
            bubble(vi, f, s->chirp * (0.6f + 0.8f * vr(v)) * (1.0f - TU), tau, amp * s->bgain * 0.35f * GB, p, wait);
        if (s->pop > 0.0f && GI > 0.001f)        /* it breaks the surface: a pop, when it has rung */
            impact(vi, 3500.0f * fm_sqrtf(v->fsc) * (0.7f + 0.6f * vr(v)), 3.0f, 0.002f, amp * s->pop * GI, p,
                   wait + (uint32_t)(tau * 2.5f * SR));
    }
    if (vr(v) < s->pi) {
        f = snap(v->fsc * fmul * DRP * s->ihi * fm_powf(s->ilo / s->ihi, sz), v->f0, TU);
        if (GI > 0.001f)
            impact(vi, f, s->iq * (1.0f + 8.0f * TU), s->idec * (0.5f + sz) * fm_powf(VS, 0.3f), amp * s->igain * GI, p,
                   wait);
    }
    c = (int)((1.0f - sz) * (float)(NP - 1) + 0.5f);
    HV[c] += amp * 0.35f * (vr(v) < 0.5f ? -1.0f : 1.0f);
    SV += (vr(v) - 0.5f) * amp * 0.5f;
}

/* the onset: a landing, then a cloud of events, dense first; the pool takes it (P_SURF: the crash of a wave) */
static void onset(voice_t *v, const scene_t *s, uint32_t w0)   /* w0: samples before it */
{
    float n = s->on_n * (0.5f + 0.5f * v->vel) * fm_sqrtf(DE) + vr(v);
    uint32_t i;
    if (s->on_gain > 0.0f && GI > 0.001f)
        impact((uint8_t)(v - V), s->on_f * v->fsc, s->on_q, s->on_dec * fm_sqrtf(VS), v->vel * s->on_gain * GI, S * 0.5f,
               w0);
    for (i = 0; i < (uint32_t)n; i++) {
        float t = vr(v);
        event(v, s, 0.0f, w0 + (uint32_t)(s->on_spread * VS * SR * t * t), 1.0f);
    }
    for (i = 0; i < 3u; i++)
        HV[i] += v->vel * (0.9f - 0.25f * (float)i) * (vr(v) < 0.5f ? -1.0f : 1.0f);
}

static void kill(uint8_t vi)                     /* a voice's events and body, gone with it */
{
    uint32_t i;
    for (i = 0; i < NBUB; i++)
        if (B[i].v == vi)
            B[i].amp0 = 0.0f;
    for (i = 0; i < NIMP; i++)
        if (I[i].v == vi)
            I[i].env0 = 0.0f;
    for (i = 0; i < 4u; i++)
        V[vi].y1[i] = V[vi].y2[i] = 0.0f;
}

void eng_note_on(int note, float vel) { eng_note_on_at(note, vel, 0); }

void eng_note_on_at(int note, float vel, uint32_t wait)
{
    const scene_t *s = &SC[P.mat];
    voice_t *v = 0;
    uint32_t i;
    if (note < 0 || note > 127)
        return;
    for (i = 0; i < NV && !v; i++)               /* the same key again: its gesture, from the start, no cut */
        if (V[i].note == note)
            v = &V[i];
    for (i = 0; i < NV && !v; i++)
        if (V[i].note < 0)
            v = &V[i];
    if (!v) {                                    /* the quietest released one, else the quietest */
        for (i = 0; i < NV; i++)
            if (!V[i].held && (!v || V[i].g < v->g))
                v = &V[i];
        if (!v)
            for (i = 0; i < NV; i++)
                if (!v || V[i].g < v->g)
                    v = &V[i];
        kill((uint8_t)(v - V));
        v->g = 0.0f;
    }
    if (v->note != note)
        v->g = 0.0f;
    v->note = (int8_t)note;
    v->held = 1;
    v->stage = 0;
    v->vel = fm_clampf(vel, 0.05f, 1.0f);
    v->fsc = fm_exp2f((float)(note - 66) / 15.0f);   /* left a bathtub, right a glass */
    v->f0 = 440.0f * fm_exp2f((float)(note - 69) / 12.0f);
    pan((float)(note - 66) / 40.0f, &v->pl, &v->pr);
    v->seed = 0x2545F491u ^ ((uint32_t)note * 0x9E3779B1u) ^ ((uint32_t)P.mat << 24);
    xs(&v->seed);
    if (CH == 0.0f)                              /* CHAOS 0: the noise too from the key, a one-shot every time */
        rng = v->seed | 1u;
    v->t = 0.0f;
    v->pv = 0.0f;
    v->lam = s->hk_a * 2.0f;
    v->x = 0.2f + 0.6f * vr(v);
    v->m = 0.0f;
    v->lvl = 0.0f;
    v->wl = 1.0f;
    v->act = v->vel;
    v->wait = wait;
    v->offw = -1;                                /* (a release waiting for the note before: not for this one) */
    if (s->proc == P_SURF)                       /* the first wave crashes now; the next comes in its own time */
        v->m = v->lvl = (0.5f + vr(v) + vr(v) * vr(v)) / s->rate * VS;
    onset(v, s, wait);
    SV += ((float)(note - 66) / 24.0f * 0.6f + (vr(v) - 0.5f) * 0.8f) * v->vel;
}

void eng_note_off(int note) { eng_note_off_at(note, 0); }

void eng_note_off_at(int note, uint32_t wait)
{
    uint32_t i;
    for (i = 0; i < NV; i++)
        if (V[i].note == note && V[i].held) {
            if (wait) {
                V[i].offw = (int32_t)wait;
                continue;
            }
            V[i].held = 0;
            V[i].stage = 2;
            V[i].offw = -1;
        }
}

static void panic(void)
{
    uint32_t i;
    for (i = 0; i < NV; i++) {
        V[i].note = -1;
        kill((uint8_t)i);
    }
    for (i = 0; i < NP; i++)
        H[i] = HV[i] = 0.0f;
    S = SV = WA = 0.0f;
}

/* ------------------------------------------------------------------ the block --- */
static void gesture(voice_t *v, uint32_t n, float dt)
{
    const scene_t *s = &SC[P.mat];
    float pour = v->held ? fm_maxf(eng_pour[v->note], eng_pour_all) : 0.0f, r, e, rf = 1.0f;
    if (v->wait >= n)                            /* not yet: it starts in a coming block */
        return;
    v->t += dt;
    v->pv = pour;
    v->act = v->vel * fm_maxf(v->g, pour);
    if (s->ramp > 0.0f) {                        /* heating up */
        rf = fm_minf(1.0f, v->t / (s->ramp * VS));
        rf *= rf;
    }
    r = s->rate * v->act * DE * fm_sqrtf(DE) / VS * rf;
    switch (s->proc) {
    case P_HAWKES:
        v->lam *= fm_expf(-dt / (s->hk_tau * VS));
        for (e = (r + v->lam * v->act) * dt; e > vr(v); e -= 1.0f) {
            event(v, s, 0.0f, (uint32_t)(vr(v) * (float)n), 1.0f);
            v->lam = fm_minf(v->lam + s->hk_a, 40.0f * s->rate);
        }
        break;
    case P_FAUCET:
        v->m += r * dt * 0.5f / (0.3f + 0.7f * v->x);   /* (a big remainder: the next one fills sooner) */
        if (v->m >= 1.0f) {
            float k = 3.5f + 0.48f * fm_minf(1.0f, r / (2.0f * s->rate));   /* the faster, the more chaotic */
            v->x = fm_clampf(k * v->x * (1.0f - v->x), 0.02f, 0.98f);
            v->m = 0.6f * v->x;
            event(v, s, 0.25f + 0.5f * (1.0f - v->x), (uint32_t)(vr(v) * (float)n), 1.0f);
        }
        break;
    case P_RELAX:
        v->m += r * dt * (0.6f + 0.8f * vr(v));
        if (v->m >= 1.0f) {
            v->m = 0.15f + 0.35f * vr(v);
            v->lvl = fm_minf(v->lvl + 0.04f, 1.5f);   /* the bottle empties: each gulp a little higher */
            event(v, s, 0.4f + 0.4f * vr(v), (uint32_t)(vr(v) * (float)n), 1.0f + v->lvl);
        }
        break;
    case P_SURF: {
        float sw = fm_clampf(1.0f - v->m / v->lvl, 0.0f, 1.0f);
        v->m -= dt;
        v->wl = fm_maxf(v->wl * fm_expf(-dt * s->rate * 3.0f / VS), 0.7f * sw * sw);   /* the drag back; the swell */
        for (e = s->foam * v->wl * v->act * DE / VS * dt; e > vr(v); e -= 1.0f)
            event(v, s, 0.0f, (uint32_t)(vr(v) * (float)n), 1.0f);
        if (v->m <= 0.0f && v->act > 0.05f) {    /* it breaks */
            v->m = v->lvl = (0.5f + vr(v) + vr(v) * vr(v)) / s->rate * VS;
            v->wl = 1.0f;
            onset(v, s, 0);
        }
        break;
    }
    default:
        for (e = r * dt; e > vr(v); e -= 1.0f)
            event(v, s, 0.0f, (uint32_t)(vr(v) * (float)n), 1.0f);
    }
    if (BA > 0.001f) {                           /* the body: its modes on the note, sweeping to it */
        uint8_t bt = s->body ? s->body : B_PIPE;
        float fb = v->f0 * fm_exp2f(s->boct - s->sweep * fm_expf(-v->t / (DEF(s->swt, 1.0f) * VS)));
        float tau = DEF(s->btau, 0.3f) * fm_sqrtf(VS) * BT, r1 = 0.0f;
        uint32_t k;
        for (k = 0; k < 4u; k++) {
            float f = fb * BRAT[bt][k], w = 6.2831853f * f / SR, rr;
            if (f > 15000.0f || f < 25.0f) {
                v->bg[k] = 0.0f;
                continue;
            }
            rr = fm_expf(-1.0f / (tau / fm_sqrtf(BRAT[bt][k]) * SR));
            if (!k)
                r1 = rr;
            v->bc[k] = 2.0f * rr * fm_cosf(w);
            v->br[k] = rr * rr;
            v->bg[k] = BLVL[bt][k] * fm_sinf(w);
        }
        v->rub = s->rub * v->act * rf * 2.0f * fm_sqrtf(1.0f - r1);   /* (rubbed: its noise to about unit level) */
    }
}

static void pool(float dt)
{
    const scene_t *s = &SC[P.mat];
    float a[NP], c2 = fm_clampf(DEF(s->c2, 0.3f) / VS, 0.01f, 0.5f);
    float damp = P.freeze ? 0.001f : DEF(s->damp, 0.03f) * fm_sqrtf(VS);
    float w = 6.2831853f * DEF(s->slosh, 1.0f) / fm_sqrtf(VS), z = P.freeze ? 0.02f : 0.12f;
    uint32_t k, st;
    HV[xs(&rng) % NP] += 0.01f * (frand() * 2.0f - 1.0f);   /* liquid is never still */
    for (st = 0; st < 2u; st++) {
        for (k = 0; k < NP; k++) {
            float l = H[k ? k - 1 : 0], r = H[k < NP - 1 ? k + 1 : NP - 1];
            a[k] = c2 * (l + r - 2.0f * H[k]) - damp * HV[k] - 0.004f * H[k];
        }
        for (k = 0; k < NP; k++) {
            HV[k] = fm_clampf(fm_flush(HV[k] + a[k]), -3.0f, 3.0f);
            H[k] = fm_clampf(H[k] + HV[k], -3.0f, 3.0f);
        }
    }
    SV += (-w * w * S - 2.0f * z * w * SV) * dt;
    S = fm_clampf(S + SV * dt, -1.5f, 1.5f);
    for (k = 0; k < NP; k++)
        HE[k] = H[k] + S * ((float)k / (float)(NP - 1) - 0.5f) * 2.2f;
}

/* the wash: noise bands whose levels, centres and places are the pool's waves; TUNE sets them on the note's harmonics
 * and narrows them, a stream that sings */
static void wash(float *bl, float *br, const float *na, const float *nb, uint32_t n)
{
    const scene_t *s = &SC[P.mat];
    float inv = 1.0f / (float)n, lvl = WA * s->wgain * (float)P.k[K_WASH] / 50.0f * TW, kq = 1.0f / (DEF(s->wq, 1.0f) * (1.0f + 12.0f * TU)),
          kn = fm_sqrtf(kq / DEF(s->wq, 1.0f));
    uint32_t k, i;
    for (k = 0; k < NP; k++) {
        float he = HE[k], f, g, a1, a2, a3, amp, tl, tr, gl = wgl[k], gr = wgr[k], dl, dr, c1 = wc1[k], c2 = wc2[k];
        const float *nz = (k & 1u) ? nb : na;
        amp = lvl * fm_clampf(0.35f + 1.3f * fm_fabsf(he) + 2.5f * fm_fabsf(HV[k]), 0.0f, 3.0f);
        if (amp < 1e-5f && gl + gr < 1e-5f) {
            wgl[k] = wgr[k] = 0.0f;
            continue;
        }
        f = s->wlo * fm_powf(s->whi / s->wlo, (float)k / (float)(NP - 1)) * WF * DRP * fm_exp2f(0.7f * he * (1.0f - TU));
        f = fm_clampf(snap(f, WF0, TU), 30.0f, 16000.0f);
        g = fm_tanf(3.14159265f * f / SR);
        a1 = 1.0f / (1.0f + g * (g + kq));
        a2 = g * a1;
        a3 = g * a2;
        pan((float)((k & 1u) ? 1 : -1) * DEF(s->width, 0.8f) * 0.7f + S * 0.5f + he * 0.2f, &tl, &tr);
        tl *= amp * kn;                          /* (the band's peak at the level; narrowed by TUNE, as loud) */
        tr *= amp * kn;
        dl = (tl - gl) * inv;
        dr = (tr - gr) * inv;
        for (i = 0; i < n; i++) {
            float v3 = nz[i] - c2, v1 = a1 * c1 + a2 * v3, v2 = c2 + a2 * c1 + a3 * v3;
            c1 = 2.0f * v1 - c1;
            c2 = 2.0f * v2 - c2;
            bl[i] += v1 * gl;
            br[i] += v1 * gr;
            gl += dl;
            gr += dr;
        }
        wc1[k] = fm_flush(c1);
        wc2[k] = fm_flush(c2);
        wgl[k] = tl;
        wgr[k] = tr;
    }
}

static void bubbles(uint8_t vi, float *bl, float *br, uint32_t n)
{
    const float top = 16000.0f * PH_HZ;
    uint32_t j, i;
    for (j = 0; j < NBUB; j++) {
        bub_t *b = &B[j];
        uint32_t ph = b->ph;
        float inc = b->inc, amp = b->amp, c = b->chirp, d = b->dec, gl = b->gl, gr = b->gr;
        if (b->amp0 == 0.0f || b->v != vi)
            continue;
        i = 0;
        if (b->wait) {
            if (b->wait >= n) {
                b->wait -= n;
                continue;
            }
            i = b->wait;
            b->wait = 0;
        }
        for (; i < n; i++) {
            float s = SIN[ph >> TSH] * amp;
            ph += (uint32_t)inc;
            inc *= c;
            amp *= d;
            bl[i] += s * gl;
            br[i] += s * gr;
        }
        b->ph = ph;
        b->inc = inc;
        b->amp = amp;
        b->chirp = 1.0f + (c - 1.0f) * b->glide;
        if (amp < 0.002f * b->amp0 || inc > top || inc < 20.0f * PH_HZ)
            b->amp0 = 0.0f;
    }
}

static void impacts(uint8_t vi, float *bl, float *br, const float *na, const float *nb, uint32_t n)
{
    uint32_t j, i;
    for (j = 0; j < NIMP; j++) {
        imp_t *m = &I[j];
        const float *nz = (j & 1u) ? nb : na;
        float env = m->env, d = m->dec, a1 = m->a1, a2 = m->a2, a3 = m->a3, c1 = m->c1, c2 = m->c2;
        float gl = m->gl * m->k, gr = m->gr * m->k;
        if (m->env0 == 0.0f || m->v != vi)
            continue;
        i = 0;
        if (m->wait) {
            if (m->wait >= n) {
                m->wait -= n;
                continue;
            }
            i = m->wait;
            m->wait = 0;
        }
        for (; i < n; i++) {
            float v3 = nz[i] * env - c2, v1 = a1 * c1 + a2 * v3, v2 = c2 + a2 * c1 + a3 * v3;
            c1 = 2.0f * v1 - c1;
            c2 = 2.0f * v2 - c2;
            env *= d;
            bl[i] += v1 * gl;
            br[i] += v1 * gr;
        }
        m->env = env;
        m->c1 = fm_flush(c1);
        m->c2 = fm_flush(c2);
        if (env < 1e-5f && fm_fabsf(c1) + fm_fabsf(c2) < 1e-4f)
            m->env0 = 0.0f;
    }
}

/* a voice: its events, through its body, under its envelope, into the mix */
static void voice(uint8_t vi, float *bl, float *br, const float *na, const float *nb, uint32_t n, const float *ek)
{
    static float xl[BLK_MAX], xr[BLK_MAX];
    voice_t *v = &V[vi];
    float g = v->g, pv = v->pv, sus = ek[3];
    uint32_t i, k, w0 = v->wait;
    int32_t off = v->offw;
    if (off >= 0)                                /* a release inside this block, or later */
        v->offw = off < (int32_t)n ? -1 : off - (int32_t)n;
    if (w0 >= n) {                               /* not yet */
        v->wait = w0 - n;
        return;
    }
    v->wait = 0;
    for (i = 0; i < n; i++)
        xl[i] = xr[i] = 0.0f;
    impacts(vi, xl, xr, na, nb, n);
    bubbles(vi, xl, xr, n);
    if (BA > 0.001f) {
        float y1[4], y2[4], bc[4], brr[4], bg[4], rub = v->rub, a = BA, pl = v->pl * a, pr = v->pr * a;
        for (k = 0; k < 4u; k++) {
            y1[k] = v->y1[k];
            y2[k] = v->y2[k];
            bc[k] = v->bc[k];
            brr[k] = v->br[k];
            bg[k] = v->bg[k];
        }
        for (i = 0; i < n; i++) {
            float x = (xl[i] + xr[i]) * 0.5f + rub * nb[n - 1 - i], y = 0.0f, o;
            for (k = 0; k < 4u; k++) {
                float t = bc[k] * y1[k] - brr[k] * y2[k] + bg[k] * x;
                y2[k] = y1[k];
                y1[k] = t;
                y += t;
            }
            o = fm_tanhf(y * 0.12f);             /* (a ceiling, not a colour) */
            xl[i] += o * pl;
            xr[i] += o * pr;
        }
        for (k = 0; k < 4u; k++) {
            v->y1[k] = fm_flush(y1[k]);
            v->y2[k] = fm_flush(y2[k]);
        }
    }
    for (i = w0; i < n; i++) {                   /* the envelope, sample by sample, from its start */
        float a;
        if ((int32_t)i == off) {
            v->held = 0;
            v->stage = 2;
        }
        if (!P.freeze) {
            if (v->stage == 0) {
                g += (1.25f - g) * ek[0];
                if (g >= 1.0f) {
                    g = 1.0f;
                    v->stage = 1;
                }
            } else if (v->stage == 1)
                g += (sus - g) * ek[1];
            else
                g -= g * ek[2];
        }
        a = fm_maxf(g, pv);
        bl[i] += xl[i] * a;
        br[i] += xr[i] * a;
    }
    v->g = g;
}

/* the space: a feedback delay network, its decay set per line */
static void space(float *bl, float *br, uint32_t n, float wet, float rt, float lift)   /* lift: the wet out louder */
{
    float gk[4], lp[4], damp = 0.45f;
    uint32_t i, k;
    for (k = 0; k < 4u; k++) {
        gk[k] = fm_exp2f(-3.0f * 3.3219f * (float)RV_LEN[k] / (rt * SR));   /* -60 dB in rt */
        lp[k] = rvl[k];
    }
    for (i = 0; i < n; i++) {
        float in = (bl[i] + br[i]) * 0.25f * wet, d[4], sum;
        for (k = 0; k < 4u; k++) {
            d[k] = (float)RV[k][rvi[k]] * (1.0f / RV_SC);
            lp[k] += (d[k] - lp[k]) * damp;
        }
        sum = (lp[0] + lp[1] + lp[2] + lp[3]) * 0.5f;
        for (k = 0; k < 4u; k++) {
            float w = (in + (lp[k] - sum)) * gk[k] * RV_SC;
            RV[k][rvi[k]] = (int16_t)fm_clampf(w, -32767.0f, 32767.0f);
            if (++rvi[k] >= RV_LEN[k])
                rvi[k] = 0;
        }
        bl[i] += (d[0] + d[2]) * wet * lift;
        br[i] += (d[1] + d[3]) * wet * lift;
    }
    for (k = 0; k < 4u; k++)
        rvl[k] = fm_flush(lp[k]);
}

/* MOTION: no LFO. DRIFT, two slow walks (to targets that jump at random) on the pitch and the density; GUST, bursts
 * of activity that come at random (or, as SYNC says, on the beats) and calm down; TIDE, a swell whose period wanders
 * (or, with SYNC, keeps to two bars) on the level and the wash */
static struct { float d1, d2, t1, t2, gt, gu, tph, tf, tft, beat; } M = {.tf = 0.12f, .tft = 0.12f};
static void motion(float dt)
{
    float d = (float)P.k[K_DRIFT] / 100.0f, g = (float)P.k[K_GUST] / 100.0f, t = (float)P.k[K_TIDE] / 100.0f;
    float sy = (float)P.k[K_SYNC] / 100.0f, dens, tv;
    int beat = (int)P.beat != (int)M.beat;
    M.beat = P.beat;
    if (frand() < dt * 0.7f)
        M.t1 = frand() * 2.0f - 1.0f;
    if (frand() < dt * 0.5f)
        M.t2 = frand() * 2.0f - 1.0f;
    M.d1 += (M.t1 - M.d1) * dt / 1.5f;
    M.d2 += (M.t2 - M.d2) * dt / 2.5f;
    DRP = fm_exp2f(d * M.d1 * 0.25f);            /* up to 3 semitones either way */
    dens = fm_exp2f(d * M.d2 * 1.2f);
    if (g > 0.0f && (frand() < dt * (0.2f + 0.6f * g) * (1.0f - sy) || (beat && frand() < sy * (0.12f + 0.35f * g)))) {
        M.gt = 0.5f + 0.5f * frand();            /* a gust: the pool and the container take it too */
        HV[xs(&rng) % NP] += g * M.gt;
        SV += (frand() - 0.5f) * g;
    }
    M.gt *= fm_expf(-dt / 0.7f);
    M.gu += (M.gt - M.gu) * fm_minf(1.0f, dt / 0.08f);
    dens *= 1.0f + 4.0f * g * M.gu;
    if (frand() < dt * 0.3f)
        M.tft = 0.06f + 0.14f * frand();
    M.tf += (M.tft - M.tf) * dt * 0.2f;
    M.tph += 6.2831853f * M.tf * dt;
    if (sy > 0.0f) {                             /* pulled to two bars of the tempo */
        float e = 6.2831853f * P.beat / 8.0f - M.tph;
        e -= 6.2831853f * fm_floorf(e / 6.2831853f + 0.5f);
        M.tph += e * fm_minf(1.0f, sy * dt * 4.0f);
    }
    M.tph -= 6.2831853f * fm_floorf(M.tph / 6.2831853f);
    tv = fm_clampf(0.5f + 0.35f * fm_sinf(M.tph) + 0.15f * fm_sinf(2.618f * M.tph), 0.0f, 1.0f);
    TG = 1.0f - t * 0.75f * (1.0f - tv);
    TW = 1.0f - t * (1.0f - tv) + t * tv * 0.6f;
    DE = dens * (1.0f - t * 0.6f * (1.0f - tv));
}

/* DRIVE: soft to fuzz, a little uneven when pushed (even harmonics), about as loud */
static void drive(float *bl, float *br, uint32_t n, float d)
{
    float G = 1.0f + 50.0f * d * d, b = 0.3f * d, ob = fm_tanhf(b), c = fm_powf(G, -0.42f);
    uint32_t i;
    if (d < 0.005f)
        return;
    for (i = 0; i < n; i++) {
        bl[i] = (fm_tanhf(bl[i] * G + b) - ob) * c;
        br[i] = (fm_tanhf(br[i] * G + b) - ob) * c;
    }
}

/* FILTER: 50 off; under it a low-pass from 18 kHz down to 35 Hz, over it a high-pass from 20 Hz up to 15 kHz */
static float fs1[2], fs2[2];
static void filt(float *bl, float *br, uint32_t n, uint8_t v, float reso)
{
    float fc, g, k, a1, a2, a3;
    uint32_t i, c;
    int hp = v > 50;
    if (v == 50) {
        fs1[0] = fs1[1] = fs2[0] = fs2[1] = 0.0f;
        return;
    }
    fc = hp ? 20.0f * fm_exp2f((float)(v - 50) / 50.0f * 9.6f) : 18000.0f * fm_exp2f(-(float)(50 - v) / 50.0f * 9.0f);
    g = fm_tanf(3.14159265f * fc / SR);
    k = 1.414f * (1.0f - reso) + 0.08f * reso;
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
    for (c = 0; c < 2u; c++) {
        float *x = c ? br : bl, s1 = fs1[c], s2 = fs2[c];
        for (i = 0; i < n; i++) {
            float v3 = x[i] - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
            s1 = 2.0f * v1 - s1;
            s2 = 2.0f * v2 - s2;
            x[i] = hp ? x[i] - k * v1 - v2 : v2;
        }
        fs1[c] = fm_flush(s1);
        fs2[c] = fm_flush(s2);
    }
}

/* DELAY: ping-pong on the tempo (left, right, left...), darker each time round; its time glides, as tape */
#define DLN 60000u                               /* 1.36 s: a longer time is halved until it fits */
#define DL_SC 16384.0f
static int16_t dll[DLN] PLAT_POOL, dlr[DLN] PLAT_POOL;
static uint32_t dli;
static float dlt = 22050.0f, dlf[2];
static void delay(float *bl, float *br, uint32_t n, float amt, float beats, float fb)
{
    float T = beats * 60.0f / fm_maxf(P.bpm, 20.0f) * SR, t = dlt, f0 = dlf[0], f1 = dlf[1];
    uint32_t i, j = dli;
    while (T > (float)(DLN - 4u))
        T *= 0.5f;
    if (amt < 0.001f && fm_fabsf(f0) + fm_fabsf(f1) < 1e-6f) {
        dlt = T;
        return;
    }
    for (i = 0; i < n; i++) {
        float rp, fr, ol, orr;
        uint32_t a, b;
        t += (T - t) * 0.0005f;
        rp = (float)j - t;
        if (rp < 0.0f)
            rp += (float)DLN;
        a = (uint32_t)rp;
        fr = rp - (float)a;
        b = a + 1u < DLN ? a + 1u : 0u;
        ol = ((float)dll[a] + ((float)dll[b] - (float)dll[a]) * fr) * (1.0f / DL_SC);
        orr = ((float)dlr[a] + ((float)dlr[b] - (float)dlr[a]) * fr) * (1.0f / DL_SC);
        f0 += (orr - f0) * 0.4f;                 /* darker each time round */
        f1 += (ol - f1) * 0.6f;
        dll[j] = (int16_t)fm_clampf(((bl[i] + br[i]) * 0.5f * amt + f0 * fb) * DL_SC, -32767.0f, 32767.0f);
        dlr[j] = (int16_t)fm_clampf(f1 * DL_SC, -32767.0f, 32767.0f);
        if (++j >= DLN)
            j = 0;
        bl[i] += ol;
        br[i] += orr;
    }
    dli = j;
    dlt = t;
    dlf[0] = fm_flush(f0);
    dlf[1] = fm_flush(f1);
}

static float ktime(uint8_t k, float lo, float span)   /* an envelope knob: lo s at 0, lo*span at 100 */
{
    return lo * fm_powf(span, (float)k / 100.0f);
}

void eng_render(int32_t *lr, uint32_t n, float gain, const eng_params_t *p)
{
    static float bl[BLK_MAX], br[BLK_MAX], na[BLK_MAX], nb[BLK_MAX];
    const scene_t *s;
    float dt = (float)n / SR, sub, wa = 0.0f, wf = WF, wf0 = WF0, ek[4], wet;
    uint32_t i, j;
    if (n > BLK_MAX)
        n = BLK_MAX;
    P = *p;
    if (P.mat >= NMAT)
        P.mat = 0;
    s = &SC[P.mat];
    VS = fm_exp2f(((float)P.k[K_VISC] - 50.0f) / 25.0f);
    CH = (float)P.k[K_CHAOS] / 100.0f;
    TU = fm_clampf(around(s->tune, P.k[K_TUNE], 1.0f), 0.0f, 1.0f);
    BA = fm_clampf(around(s->bamt, P.k[K_TONE], 0.6f), 0.0f, 2.0f);
    BT = fm_exp2f(((float)P.k[K_BODY] - 50.0f) / 25.0f);   /* the ring: a quarter .. four times the scene's */
    GB = (float)P.k[K_BUB] / 50.0f;
    GI = (float)P.k[K_DROP] / 50.0f;
    motion(dt);
    /* (the times as shown: the attack reaches the top in it, the decay and the release fall 60 dB in theirs) */
    ek[0] = P.k[K_ATK] ? 1.0f - fm_expf(-1.6f / (ktime(P.k[K_ATK], 0.001f, 4000.0f) * SR)) : 1.0f;
    ek[1] = 1.0f - fm_expf(-6.9f / (ktime(P.k[K_DEC], 0.005f, 800.0f) * SR));
    ek[2] = 1.0f - fm_expf(-6.9f / (ktime(P.k[K_REL], 0.005f, 1600.0f) * SR));
    ek[3] = (float)P.k[K_SUS] / 100.0f;
    while (qt != qh) {                           /* the keys since the last block */
        uint32_t t = qt;
        BARRIER();
        if (Q[t & 31u].t == EV_ON)
            eng_note_on(Q[t & 31u].note, Q[t & 31u].f);
        else if (Q[t & 31u].t == EV_OFF)
            eng_note_off(Q[t & 31u].note);
        else if (Q[t & 31u].t == EV_TILT) {
            float f = Q[t & 31u].f;
            SV += f;
            HV[xs(&rng) % NP] += f * 0.8f;   /* (shaken: the wash surges too) */
            for (j = 0; j < NV; j++)         /* and the liquid hits the walls */
                if (V[j].note >= 0 && !V[j].wait && V[j].act > 0.05f)
                    event(&V[j], s, fm_minf(0.8f, fm_fabsf(f) * 0.4f), (uint32_t)(frand() * (float)n), 1.0f);
        } else
            panic();
        qt = t + 1u;
    }
    for (j = 0; j < NV; j++)
        if (V[j].note >= 0) {
            gesture(&V[j], n, dt);
            wf = V[j].fsc;                       /* (the last one's size and note: the wash glides to them) */
            wf0 = V[j].f0;
        }
    WF += (wf - WF) * 0.03f;
    WF0 += (wf0 - WF0) * 0.2f;
    pool(dt);
    for (i = 0; i < n; i++) {
        bl[i] = br[i] = 0.0f;
        na[i] = (float)(int32_t)xs(&rng) * (1.0f / 2147483648.0f);
        nb[i] = (float)(int32_t)xs(&rng) * (1.0f / 2147483648.0f);
    }
    for (j = 0; j < NV; j++)
        if (V[j].note >= 0) {
            voice((uint8_t)j, bl, br, na, nb, n, ek);
            wa += V[j].vel * fm_maxf(V[j].g, V[j].pv) * V[j].wl;
            if (V[j].stage == 2 && V[j].g < 3e-4f && V[j].pv < 0.01f && !P.freeze) {
                V[j].note = -1;                  /* released and silent: free, its events with it */
                kill((uint8_t)j);
            }
        }
    WA = fm_minf(wa, 1.5f);                      /* (each band's gain ramps across the block) */
    wash(bl, br, na, nb, n);
    sub = fm_minf(1.0f, s->sub);
    if (sub > 0.005f) {                          /* submerged: a low-pass the slosh moves, a little resonant */
        float fc = fm_clampf(18000.0f * fm_exp2f(-sub * 7.0f + S * sub * 0.8f), 60.0f, 18000.0f);
        float g = fm_tanf(3.14159265f * fc / SR), k = 2.0f - 2.0f * (0.1f + 0.45f * sub);
        float a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
        for (i = 0; i < n; i++) {
            float v3 = bl[i] - fb[0], v1 = a1 * fl[0] + a2 * v3, v2 = fb[0] + a2 * fl[0] + a3 * v3;
            fl[0] = 2.0f * v1 - fl[0];
            fb[0] = 2.0f * v2 - fb[0];
            bl[i] = v2;
            v3 = br[i] - fb[1];
            v1 = a1 * fl[1] + a2 * v3;
            v2 = fb[1] + a2 * fl[1] + a3 * v3;
            fl[1] = 2.0f * v1 - fl[1];
            fb[1] = 2.0f * v2 - fb[1];
            br[i] = v2;
        }
        for (i = 0; i < 2u; i++) {
            fl[i] = fm_flush(fl[i]);
            fb[i] = fm_flush(fb[i]);
        }
    }
    {                                            /* the scene's level, the tide's on it */
        static float tg = 1.0f;
        float dtg = (TG - tg) / (float)n;
        for (i = 0; i < n; i++) {
            OG += (DEF(s->out, 1.0f) - OG) * 0.0005f;
            tg += dtg;
            bl[i] *= OG * tg;
            br[i] *= OG * tg;
        }
    }
    {                                            /* the effects, in order: DRIVE, FILTER, DELAY, SPACE */
        static const float BEATS[7] = {0.125f, 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f};
        drive(bl, br, n, (float)P.k[K_DRIVE] / 100.0f);
        filt(bl, br, n, P.k[K_FILT], (float)P.k[K_RESO] / 100.0f);
        delay(bl, br, n, (float)P.k[K_DELAY] / 100.0f, BEATS[P.k[K_TIME] < 7 ? P.k[K_TIME] : 3],
              (float)P.k[K_FDBK] / 100.0f * 0.92f);
        wet = fm_clampf(around(s->rwet, P.k[K_SPACE], 0.4f), 0.0f, 0.9f);
        space(bl, br, n, wet, fm_minf(12.0f, DEF(s->rt, 1.5f) * (P.k[K_SPACE] > 50 ? 1.0f + (float)(P.k[K_SPACE] - 50) / 25.0f : 1.0f)
                                                * fm_exp2f(((float)P.k[K_SIZE] - 50.0f) / 25.0f)),
              1.0f + 2.0f * fm_maxf(0.0f, (float)P.k[K_SPACE] - 50.0f) / 50.0f);   /* (over 50: up to 3 times) */
    }
    for (i = 0; i < n; i++) {                    /* a soft ceiling */
        lr[2 * i] = (int32_t)(fm_tanhf(bl[i]) * gain);
        lr[2 * i + 1] = (int32_t)(fm_tanhf(br[i]) * gain);
    }
    for (i = 0; i < NP; i++)                     /* what the screen draws */
        eng_view.h[i] = HE[i];
    eng_view.slosh = S;
    for (i = 0; i < NBUB; i++) {
        const bub_t *b = &B[i];
        eng_view.bub[i].size = b->amp0 > 0.0f && !b->wait
                                   ? 1.0f + 5.0f * (1.0f - fm_clampf(fm_log2f(b->inc / PH_HZ / 100.0f) / 7.0f, 0.0f, 1.0f))
                                   : 0.0f;
        eng_view.bub[i].rise = b->amp0 > 0.0f ? 1.0f - b->amp / b->amp0 : 0.0f;
        eng_view.bub[i].x = b->x;
    }
    for (i = 0; i < NIMP; i++) {
        const imp_t *m = &I[i];
        eng_view.imp[i].life = m->env0 > 0.0f && !m->wait ? m->env / m->env0 : 0.0f;
        eng_view.imp[i].x = m->x;
    }
    for (i = 0; i < NV; i++) {
        eng_view.voice[i].note = V[i].held ? V[i].note : -1;
        eng_view.voice[i].act = V[i].note >= 0 ? fm_maxf(V[i].g, V[i].pv) : 0.0f;
    }
}

int eng_voices(void)
{
    int c = 0;
    uint32_t i;
    for (i = 0; i < NV; i++)
        c += V[i].note >= 0;
    return c;
}

int eng_bubbles(void)
{
    int c = 0;
    uint32_t i;
    for (i = 0; i < NBUB; i++)
        c += B[i].amp0 > 0.0f;
    return c;
}

int eng_impacts(void)
{
    int c = 0;
    uint32_t i;
    for (i = 0; i < NIMP; i++)
        c += I[i].env0 > 0.0f;
    return c;
}
