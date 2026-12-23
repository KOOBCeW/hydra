/* HYDRA's engine: a library of liquids, played as gestures, in tune.
 *
 * A key starts a GESTURE: a physical process that throws micro-events (drops, bubbles, impacts, pops) into one shared
 * body of liquid. Nothing moves by an LFO; everything moves because something happened:
 *   - the timing comes from physical processes: a dripping faucet (a logistic map: irregular, period-doubling), a
 *     self-exciting cloud (each event makes the next more likely: crackle, bursts), a reservoir that fills and gulps,
 *     waves that come in sets at irregular times and drag back, rain;
 *   - the sizes follow a power law, as in nature: many tiny events, a few big ones; big ones are lower, louder, longer;
 *   - every event pushes the pool (a 1D wave field) and the container; the pool shapes the WASH, a bank of noise bands.
 * It is in tune: each voice has a BODY (a glass, a metal basin, a bottle, a pipe, a tin roof...) whose modes sit on the
 * key's note, rung by the events; TUNE pulls the bubbles, the impacts and the wash onto the note's harmonics.
 * Each voice has its own ADSR on everything it makes (for layering drums). MOTION moves the whole without an LFO: DRIFT
 * (a slow wander of pitch and density), GUST (bursts of activity that calm down), TIDE (an irregular swell), SYNC (how
 * much the gusts and the tide keep to the tempo). The sum goes through DRIVE, a FILTER (low-pass left, high-pass
 * right), a ping-pong DELAY on the tempo and the SPACE (a small feedback delay network). CHAOS 0 makes each key the
 * same gesture every time. */
#pragma once
#include <stdint.h>

#define NV 8                 /* gestures at once */
#define NP 8                 /* cells of the pool = bands of the wash */
#define NBUB 48              /* bubbles alive at once */
#define NIMP 20              /* impacts (noise through a resonator: drops landing, pops, thunks) */

/* the library: families of scenes */
enum { F_DROPS, F_RAIN, F_FLOW, F_SEA, F_VESSEL, F_FIZZ, F_THICK, F_DEEP, NFAM };
extern const char *const FAM_NAME[NFAM];
#define NMAT 52
extern const char *const MAT_NAME[NMAT];
extern const uint8_t MAT_FAM[NMAT];

/* the player's controls, 0..100 (K_TIME: 0..6, 1/32 .. 1/2). The mix (BUB, DROP, WASH, TONE), BODY, TUNE and SPACE:
 * 50 is the scene's own, 0 none, 100 the most. FILT: 50 off, under it low-pass, over it high-pass */
enum { K_BUB, K_DROP, K_WASH, K_TONE, K_ATK, K_DEC, K_SUS, K_REL, K_TUNE, K_BODY, K_VISC, K_CHAOS,
       K_DRIFT, K_GUST, K_TIDE, K_SYNC, K_DRIVE, K_FILT, K_DELAY, K_SPACE, K_TIME, K_FDBK, K_SIZE, K_RESO, NK };
enum { SCALE_CHROM, SCALE_MAJOR, SCALE_MINOR, SCALE_PENTA, NSCALE };
typedef struct {
    uint8_t mat;
    uint8_t k[NK];
    uint8_t freeze;          /* every gesture keeps flowing */
    uint8_t scale;           /* SCALE_*: the harmonics TUNE may pull to */
    float bpm, beat;         /* the tempo; the beat now (for SYNC and the delay) */
} eng_params_t;

/* what the screen draws: a snapshot the render writes once a block */
typedef struct {
    float h[NP];             /* the surface, slosh included */
    float slosh;
    struct { float x, rise, size; } bub[NBUB];   /* rise 0 (born, at the bottom) .. 1 (gone); size 0 = none */
    struct { float x, life; } imp[NIMP];         /* life 1 (just landed) .. 0 */
    struct { int8_t note; float act; } voice[NV];   /* note -1: not held; act: its envelope */
} eng_view_t;
extern volatile eng_view_t eng_view;

void eng_init(void);
/* from the main loop: queued, played at the next block */
void eng_post_on(int note, float vel);
void eng_post_off(int note);
void eng_post_tilt(float d);
void eng_post_panic(void);
/* pressure per MIDI note and for all (CC1, channel pressure), 0..1: written from anywhere, read by the render */
extern volatile float eng_pour[128], eng_pour_all;
/* the render's own context (MIDI in) */
void eng_note_on(int note, float vel);
void eng_note_off(int note);
/* the same, wait samples into the coming blocks (the sequencer's and the arp's, on time to the sample) */
void eng_note_on_at(int note, float vel, uint32_t wait);
void eng_note_off_at(int note, uint32_t wait);
/* out: n stereo frames, 24-bit; gain = MASTER's, as a factor on full scale */
void eng_render(int32_t *lr, uint32_t n, float gain, const eng_params_t *p);
int eng_voices(void);
int eng_bubbles(void);
int eng_impacts(void);
