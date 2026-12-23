/* HYDRA: the app. A key starts a liquid gesture in tune (its note: the body's pitch; velocity: energy; pressure: it
 * keeps pouring). PRESET the scene (52, in 8 families), ALGO jumps a family, SELECT shakes the container, SEL freezes.
 * A button opens a page, K1..K4 its four: HOME (MIX) bubbles, drops, noise, tone; ENV attack, decay, sustain, release;
 * EDIT (TONE) tune, body, viscosity, chaos; LFO (MOTION) drift, gust, tide, sync; FX drive, filter, delay, reverb, and
 * again its details; GLO tempo, swing, MIDI channel, scale; ARP (on and off at a touch) rate, mode, chance, scatter;
 * SEQ pattern, length, transpose, chance. PLAY plays the pattern, REC records into it (held 2 s: cleared).
 * The screen is the tank: its surface is the pool that shapes the wash, every bubble drawn is a bubble heard, every
 * splash a drop landing; on SEQ the pattern is a row of bricks. Part of the unity build (device/unity.c,
 * host/plat_host.c): gfx.c and announce.c are in scope; the sound is engine.c's. */
#include "fastmath.h"
#include "engine.h"

#define SET_MAGIC 0x48594431u            /* "HYD1" */

/* the pages, by button: K1..K4 move the page's four parameters. FX twice: its second page (the details) */
enum { PG_MIX, PG_ENV, PG_TONE, PG_MOT, PG_FX, PG_FX2, PG_GLO, PG_ARP, PG_SEQ, NPG };
static const char *const PG_NAME[NPG] = {"MIX", "ENV", "TONE", "MOTION", "FX", "FX 2", "GLO", "ARP", "SEQ"};
static const char *const PG_TAB[NPG] = {"MX", "EN", "TN", "MO", "FX", "FX", "GL", "AR", "SQ"};
static const uint8_t PG_BTN[NPG] = {B_HOME, B_ENV, B_EDIT, B_LFO, B_FX, B_FX, B_GLO, B_ARP, B_SEQ};

/* the parameters, page by page (page * 4 + knob). P_ATK..P_CHAOS are the engine's K_ATK..K_CHAOS in order */
enum { P_BUB, P_DROP, P_NOISE, P_TONEL, P_ATK, P_DEC, P_SUS, P_REL, P_TUNE, P_BODY, P_VISC, P_CHAOS,
       P_DRIFT, P_GUST, P_TIDE, P_SYNC, P_DRIVE, P_FILT, P_DELAY, P_VERB, P_TIME, P_FDBK, P_SIZE, P_RESO,
       P_BPM, P_SWING, P_CHAN, P_SCALE, P_RATE, P_MODE, P_ACH, P_SCAT, P_PAT, P_LEN, P_TRSP, P_SCH, NPAR };
enum { V_NUM, V_PCT, V_MS, V_LIST, V_FILT, V_SIGN, V_CHAN, V_PAT };   /* how a value reads */
static const char *const L_RATE[] = {"1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
static const char *const L_MODE[] = {"UP", "DOWN", "RAND", "CHORD"};
static const char *const L_SCALE[] = {"CHROM", "MAJOR", "MINOR", "PENTA"};
static const char *const L_TIME[] = {"1/32", "1/16", "1/8", "1/8D", "1/4", "1/4D", "1/2"};
typedef struct {
    const char *sh, *name;               /* on the page; said and shown when turned */
    int16_t lo, hi, def;
    uint8_t step, kind;                  /* a detent's step; V_* */
    const char *const *list;
} par_t;
static const par_t PAR[NPAR] = {
    {"BUBBLE", "BUBBLES", 0, 100, 50, 2, V_NUM, 0},   {"DROP", "DROPS", 0, 100, 50, 2, V_NUM, 0},
    {"NOISE", "NOISE", 0, 100, 50, 2, V_NUM, 0},      {"TONE", "TONE", 0, 100, 50, 2, V_NUM, 0},
    {"ATK", "ATTACK", 0, 100, 0, 2, V_MS, 0},         {"DEC", "DECAY", 0, 100, 70, 2, V_MS, 0},
    {"SUS", "SUSTAIN", 0, 100, 60, 2, V_PCT, 0},      {"REL", "RELEASE", 0, 100, 70, 2, V_MS, 0},
    {"TUNE", "TUNE", 0, 100, 50, 2, V_NUM, 0},        {"BODY", "BODY", 0, 100, 50, 2, V_NUM, 0},
    {"VISC", "VISC", 0, 100, 50, 2, V_NUM, 0},        {"CHAOS", "CHAOS", 0, 100, 50, 2, V_NUM, 0},
    {"DRIFT", "DRIFT", 0, 100, 0, 2, V_NUM, 0},       {"GUST", "GUST", 0, 100, 0, 2, V_NUM, 0},
    {"TIDE", "TIDE", 0, 100, 0, 2, V_NUM, 0},         {"SYNC", "SYNC", 0, 100, 0, 2, V_PCT, 0},
    {"DRIVE", "DRIVE", 0, 100, 0, 2, V_NUM, 0},       {"FILTER", "FILTER", 0, 100, 50, 2, V_FILT, 0},
    {"DELAY", "DELAY", 0, 100, 0, 2, V_NUM, 0},       {"VERB", "REVERB", 0, 100, 50, 2, V_NUM, 0},
    {"TIME", "DELAY TIME", 0, 6, 3, 1, V_LIST, L_TIME}, {"FDBK", "FEEDBACK", 0, 100, 40, 2, V_PCT, 0},
    {"SIZE", "SIZE", 0, 100, 50, 2, V_NUM, 0},        {"RESO", "RESONANCE", 0, 100, 20, 2, V_NUM, 0},
    {"BPM", "TEMPO", 40, 240, 120, 1, V_NUM, 0},      {"SWING", "SWING", 0, 100, 0, 2, V_PCT, 0},
    {"CHAN", "MIDI CHANNEL", 0, 16, 0, 1, V_CHAN, 0}, {"SCALE", "SCALE", 0, 3, 0, 1, V_LIST, L_SCALE},
    {"RATE", "ARP RATE", 0, 5, 3, 1, V_LIST, L_RATE}, {"MODE", "ARP MODE", 0, 3, 0, 1, V_LIST, L_MODE},
    {"CHANCE", "CHANCE", 0, 100, 100, 2, V_PCT, 0},   {"SCATTER", "SCATTER", 0, 100, 0, 2, V_NUM, 0},
    {"PAT", "PATTERN", 0, 7, 0, 1, V_PAT, 0},         {"LENGTH", "LENGTH", 1, 64, 16, 1, V_NUM, 0},
    {"TRANSP", "TRANSPOSE", -12, 12, 0, 1, V_SIGN, 0}, {"CHANCE", "STEP CHANCE", 0, 100, 100, 2, V_PCT, 0},
};

typedef struct {
    uint32_t magic;
    int8_t octave;                       /* -2 .. +2 */
    uint8_t mat, page;
    int16_t v[NPAR];                     /* P_*; LENGTH, TRANSPOSE and STEP CHANCE live in the pattern */
} settings_t;
static settings_t set;
static uint8_t set_dirty, frozen;

/* the patterns: 64 steps of up to 4 notes (note 0: none), the length, the transposition and the chance their own */
#define NPAT 8
#define NSTEP 64
#define NSLOT 4
typedef struct { uint8_t note, vel, len; } snote_t;
typedef struct {
    int16_t len, trsp, chance;
    snote_t st[NSTEP][NSLOT];
} pattern_t;
static pattern_t pat[NPAT];

/* the transport, the render's (the main loop asks: req; it flips rec and arp itself) */
static struct {
    volatile uint8_t play, rec, arp, cur;   /* cur: the pattern playing (set.v[P_PAT] waits for the round's end) */
    volatile uint8_t req;                   /* from the main loop: 1 play, 2 stop */
    volatile uint8_t ext;                   /* following a MIDI clock */
    volatile int32_t step;                  /* the step now */
    volatile float frac, aph, bpm;          /* where in the step; where in the arp's; the tempo followed */
    uint32_t tick, atick, g;                /* ticks (24 a beat) since PLAY; the arp's; steps since PLAY */
    float tnext, per;                       /* samples to the next tick (internal clock); a tick's samples */
    float since;                            /* samples since the last tick */
    uint32_t ext_quiet;                     /* samples since the last external tick */
    volatile int8_t arp_last[4];            /* the notes the arp played last (the screen's drops) */
} sq = {.arp_last = {-1, -1, -1, -1}, .per = 918.75f};

static int16_t *pref(int i)              /* where a parameter lives */
{
    pattern_t *p = &pat[set.v[P_PAT]];
    return i == P_LEN ? &p->len : i == P_TRSP ? &p->trsp : i == P_SCH ? &p->chance : &set.v[i];
}

/* an envelope knob's time in ms, as the engine reads it (0: none, for the attack); i: 0..3 */
static uint32_t env_ms(int i)
{
    static const float LO[4] = {1.0f, 5.0f, 0.0f, 5.0f}, SPAN[4] = {4000.0f, 800.0f, 1.0f, 1600.0f};
    if (i == 0 && !set.v[P_ATK])
        return 0;
    return (uint32_t)(LO[i] * fm_powf(SPAN[i], (float)set.v[P_ATK + i] / 100.0f) + 0.5f);
}

/* ------------------------------------------------------------------ sound --- */
/* everything that plays is the render's: the keys come through a queue, MIDI is read here, and the clock, the arp and
 * the sequencer place their notes into the blocks to the sample (eng_note_on_at) */
static uint32_t arng = 0x1234567u;
static float arand(void)                 /* 0 .. 1 */
{
    arng ^= arng << 13;
    arng ^= arng >> 17;
    arng ^= arng << 5;
    return (float)(arng >> 8) * (1.0f / 16777216.0f);
}

static struct { int8_t note; uint8_t vel; } kq[32];   /* the panel's keys, main loop to render (vel 0: off) */
static volatile uint32_t kqh, kqt;
static void key_post(int32_t note, uint32_t vel)
{
    uint32_t h = kqh;
    if (h - kqt >= 32u)
        return;
    kq[h & 31u].note = (int8_t)note;
    kq[h & 31u].vel = (uint8_t)vel;
    __asm__ volatile("" ::: "memory");
    kqh = h + 1u;
}

static uint8_t arp_n, arp_note[16], arp_vel[16];   /* the keys held, for the arp, in the order played */
static uint32_t arp_i, seq_played;   /* (the host's checks) */
static uint16_t rec_ref[128];            /* a note being recorded: its step * NSLOT + slot + 1 (0: none) */
static float rec_at[128];                /* from when, in steps */
static uint8_t fresh[NSTEP];             /* slots just recorded ahead of the step: not played this round */

static float steps_now(void)             /* steps since PLAY, at this block's start */
{
    return sq.tick ? ((float)(sq.tick - 1u) + fm_minf(1.0f, sq.since / sq.per)) / 6.0f : 0.0f;
}

static void rec_on(int note, uint32_t vel)   /* on the nearest step; ahead of the step: not played until next round */
{
    pattern_t *p = &pat[sq.cur];
    float pos = steps_now();
    int32_t ga = (int32_t)(pos + 0.5f), d = ga - ((int32_t)sq.g - 1), st, j;
    st = ((sq.step + d) % p->len + p->len) % p->len;
    for (j = 0; j < NSLOT - 1 && p->st[st][j].note && p->st[st][j].note != note; j++)
        ;
    p->st[st][j].note = (uint8_t)note;
    p->st[st][j].vel = (uint8_t)vel;
    p->st[st][j].len = 1;
    if (d > 0)
        fresh[st] |= (uint8_t)(1u << j);
    rec_ref[note] = (uint16_t)(st * NSLOT + j + 1);
    rec_at[note] = pos;
}

static void rec_off(int note)            /* its length, in steps */
{
    uint32_t r = rec_ref[note];
    if (!r)
        return;
    pat[sq.cur].st[(r - 1u) / NSLOT][(r - 1u) % NSLOT].len =
        (uint8_t)clamp((int32_t)(steps_now() - rec_at[note] + 0.5f), 1, NSTEP);
    rec_ref[note] = 0;
}

static void note_in(int note, uint32_t vel)   /* a key or a MIDI note (vel 0: off): to the arp or to the sound */
{
    uint32_t i;
    if (note < 0 || note > 127)
        return;
    if (vel) {
        if (sq.arp) {
            for (i = 0; i < arp_n && arp_note[i] != note; i++)
                ;
            if (i == arp_n && arp_n < 16u)
                arp_n++;
            if (i < 16u) {
                arp_note[i] = (uint8_t)note;
                arp_vel[i] = (uint8_t)vel;
            }
        } else {
            eng_note_on(note, (float)vel / 127.0f);
        }
        if (sq.rec && sq.play)
            rec_on(note, vel);
    } else {
        for (i = 0; i < arp_n; i++)
            if (arp_note[i] == note) {
                for (; i + 1u < arp_n; i++) {
                    arp_note[i] = arp_note[i + 1u];
                    arp_vel[i] = arp_vel[i + 1u];
                }
                arp_n--;
                break;
            }
        eng_note_off(note);
        rec_off(note);
    }
}

/* SCALE on TRANSPOSE: the pattern's notes moved by degrees of the scale from its lowest note (CHROM: semitones) */
static int transpose(int note, int root, int t)
{
    static const uint16_t MASK[4] = {0xFFF, 0xAB5, 0x5AD, 0x295};
    int d = note - root, oc = d >= 0 ? d / 12 : (d - 11) / 12, pc = d - oc * 12, deg[12], n = 0, k, idx = 0, rest;
    if (!t)
        return note;
    for (k = 0; k < 12; k++)
        if (MASK[set.v[P_SCALE]] >> k & 1u) {
            if (k <= pc)
                idx = n;                 /* the degree at or under it (a note off the scale keeps its distance) */
            deg[n++] = k;
        }
    rest = pc - deg[idx];
    idx += t;
    oc += idx >= 0 ? idx / n : (idx - n + 1) / n;
    idx = (idx % n + n) % n;
    return clamp(root + oc * 12 + deg[idx] + rest, 0, 127);
}

static uint32_t swing_wait(uint32_t i16, float step)   /* the odd 16ths, late by up to half a step */
{
    return (i16 & 1u) ? (uint32_t)((float)set.v[P_SWING] / 100.0f * 0.5f * step) : 0u;
}

static void seq_step(uint32_t off, float step)   /* a step: its notes, at their chance, transposed */
{
    pattern_t *p;
    int j, root = 127, s2, k;
    if (sq.tick) {
        if (++sq.step >= pat[sq.cur].len) {
            sq.step = 0;
            sq.cur = (uint8_t)set.v[P_PAT];   /* the round's end: the one waiting comes in */
        }
    } else {
        sq.step = 0;
        sq.cur = (uint8_t)set.v[P_PAT];
    }
    sq.g++;
    p = &pat[sq.cur];
    if (sq.step >= p->len)
        sq.step = 0;
    if (p->trsp)
        for (s2 = 0; s2 < p->len; s2++)
            for (k = 0; k < NSLOT; k++)
                if (p->st[s2][k].note && p->st[s2][k].note < root)
                    root = p->st[s2][k].note;
    for (j = 0; j < NSLOT; j++) {
        const snote_t *e = &p->st[sq.step][j];
        uint32_t w = off + swing_wait((uint32_t)sq.step, step);
        int nt;
        if (fresh[sq.step] >> j & 1u) {
            fresh[sq.step] &= (uint8_t)~(1u << j);
            continue;
        }
        if (!e->note || arand() * 100.0f >= (float)p->chance)
            continue;
        nt = transpose(e->note, root, p->trsp);
        seq_played++;
        eng_note_on_at(nt, (float)e->vel / 127.0f, w);
        eng_note_off_at(nt, w + (uint32_t)((float)e->len * step) - 32u);
    }
}

static const uint8_t ARP_TICKS[6] = {24, 12, 8, 6, 4, 3};   /* L_RATE's, in ticks */
static void arp_step(uint32_t off, float len)   /* the arp: the keys held, in MODE's order, at its CHANCE, SCATTERed */
{
    uint8_t srt[16];
    uint32_t i, a, n = arp_n, w, gate;
    int mode = set.v[P_MODE];
    float sc = (float)set.v[P_SCAT] / 100.0f, r;
    if (!n)
        return;
    for (i = 0; i < n; i++) {                /* low to high */
        for (a = i; a > 0 && srt[a - 1u] > arp_note[i]; a--)
            srt[a] = srt[a - 1u];
        srt[a] = arp_note[i];
    }
    if (arand() * 100.0f >= (float)set.v[P_ACH]) {
        arp_i++;
        return;
    }
    r = arand();
    w = off + (ARP_TICKS[set.v[P_RATE]] == 6 ? swing_wait(sq.atick / 6u, len) : 0u) + (uint32_t)(r * r * sc * 0.45f * len);
    gate = w + (uint32_t)(len * 0.5f);
    for (i = 0; i < 4u; i++)
        sq.arp_last[i] = -1;
    for (i = 0; i < n; i++) {
        uint32_t pick = mode == 0 ? arp_i % n : mode == 1 ? n - 1u - arp_i % n : mode == 2 ? (uint32_t)(arand() * (float)n) % n : i;
        uint32_t vi;
        float v;
        if (mode != 3 && i)
            break;
        for (vi = 0; vi < n && arp_note[vi] != srt[pick]; vi++)
            ;
        v = (float)arp_vel[vi < n ? vi : 0] / 127.0f * (1.0f - sc * 0.35f * arand());
        eng_note_on_at(srt[pick], v, w);
        eng_note_off_at(srt[pick], gate);
        if (i < 4u)
            sq.arp_last[i] = (int8_t)srt[pick];
    }
    arp_i++;
}

static void tick(uint32_t off)           /* a clock tick (24 a beat): out by USB, the arp's steps, the sequencer's */
{
    float step = sq.per * 6.0f;
    uint32_t at = ARP_TICKS[set.v[P_RATE]];
    if (!sq.ext)
        plat_midi_send(0x0Fu | 0xF8u << 8, TO_USB);
    if (sq.arp && sq.atick % at == 0u)
        arp_step(off, sq.per * (float)at);
    if (sq.play) {
        if (sq.tick % 6u == 0u)
            seq_step(off, step);
        sq.tick++;
    }
    sq.atick++;
    sq.since = -(float)off;              /* (from the block's start: the tick was off samples into it) */
}

static void transport(int on, int from_midi)   /* PLAY and STOP, ours or the computer's */
{
    if (on) {
        sq.tick = sq.atick = sq.g = 0;
        sq.step = 0;
        sq.cur = (uint8_t)set.v[P_PAT];
        sq.play = 1;
        if (!sq.ext)
            sq.tnext = 0.0f;             /* (the first tick now) */
        if (!from_midi && !sq.ext)
            plat_midi_send(0x0Fu | 0xFAu << 8, TO_USB);
    } else {
        sq.play = 0;
        sq.rec = 0;
        if (!from_midi && !sq.ext)
            plat_midi_send(0x0Fu | 0xFCu << 8, TO_USB);
    }
}

static volatile uint32_t midi_count;
static void midi_in(void)                /* the render's: notes (on CHAN), pressure and CC1 pour; the clock, start, stop */
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = pkt >> 24, c = st & 0xF0u;
        if (st == 0xF8u) {               /* the computer's clock: we follow it */
            if (sq.ext && sq.ext_quiet < 44100u)
                sq.per += (fm_clampf((float)sq.ext_quiet, 200.0f, 20000.0f) - sq.per) * 0.2f;
            sq.ext = 1;
            sq.ext_quiet = 0;
            tick(0);
            continue;
        }
        if (st == 0xFAu || st == 0xFBu) {
            sq.ext = 1;
            sq.ext_quiet = 0;
            if (st == 0xFAu)
                transport(1, 1);
            else
                sq.play = 1;
            continue;
        }
        if (st == 0xFCu) {
            transport(0, 1);
            continue;
        }
        if (st >= 0xF0u)
            continue;
        if (set.v[P_CHAN] && (st & 0x0Fu) != (uint32_t)(set.v[P_CHAN] - 1))
            continue;
        midi_count++;
        if (c == 0x90u && d2)
            note_in((int)d1, d2);
        else if (c == 0x80u || c == 0x90u) {
            note_in((int)d1, 0);
            eng_pour[d1] = 0.0f;
        } else if (c == 0xA0u)
            eng_pour[d1] = (float)d2 / 127.0f;
        else if (c == 0xD0u)
            eng_pour_all = (float)d1 / 127.0f;
        else if (c == 0xB0u && d1 == 1u)
            eng_pour_all = (float)d2 / 127.0f;
        else if (c == 0xB0u && (d1 == 120u || d1 == 123u))
            eng_post_panic();
    }
}

/* the intro's sound, in step with its picture (intro_band): the drop lands deep with a bubble, a chord swells out of
 * it, a glass bell for each letter of HYDRA as it rises, two sparks with the glint, a tiny drop for each letter typed,
 * and it all goes into a long room as the picture dithers away. Its own little synth and room: the scene's left alone */
typedef struct { float ph, inc, ginc, lim, amp, env, att, dec, pan; uint32_t wait; } iosc_t;
#define NIOSC 40
static iosc_t io[NIOSC];
static volatile uint8_t isnd_go, isnd_skip;   /* from the main loop: start; a touch ended the intro (fade fast) */
static uint8_t isnd_on;
static uint32_t isnd_t;                  /* samples since it started */
static float isnd_fade = 1.0f, ipad_ph[12];
#define IRV_N 4
static const uint16_t IRV_LEN[IRV_N] = {1201, 1559, 1867, 2251};
static int16_t irv0[1201] PLAT_POOL, irv1[1559] PLAT_POOL, irv2[1867] PLAT_POOL, irv3[2251] PLAT_POOL;
static int16_t *const IRV[IRV_N] = {irv0, irv1, irv2, irv3};
static uint16_t irvi[IRV_N];
static float irvl[IRV_N];

static void iosc(float f, float amp, float att_s, float dec_s, float pan, float glide, float lim, uint32_t wait)
{
    uint32_t i;
    for (i = 0; i < NIOSC && io[i].amp > 0.0f; i++)
        ;
    if (i == NIOSC)
        return;
    io[i].ph = 0.0f;
    io[i].inc = f / 44100.0f;
    io[i].ginc = glide;                  /* the pitch's factor a sample, until lim (Hz) */
    io[i].lim = lim / 44100.0f;
    io[i].amp = amp;
    io[i].env = 0.0f;
    io[i].att = 1.0f - fm_expf(-1.0f / (att_s * 44100.0f));
    io[i].dec = fm_expf(-6.9f / (dec_s * 44100.0f));
    io[i].pan = pan;
    io[i].wait = wait;
}

static float glide_to(float from, float to, float secs) { return fm_expf(fm_logf(to / from) / (secs * 44100.0f)); }

static void ibell(float f, float a, float pan, uint32_t w)   /* glass: four partials, the high ones gone first */
{
    iosc(f, a, 0.003f, 2.4f, pan, 1.0f, 0.0f, w);
    iosc(f * 2.0f, a * 0.35f, 0.002f, 1.0f, pan, 1.0f, 0.0f, w);
    iosc(f * 3.01f, a * 0.15f, 0.001f, 0.45f, pan, 1.0f, 0.0f, w);
    iosc(f * 4.2f, a * 0.1f, 0.001f, 0.25f, pan, 1.0f, 0.0f, w);
}

static void intro_events(uint32_t t0, uint32_t n)   /* the ones that fall in samples t0 .. t0+n */
{
    static const uint16_t BELL_MS[5] = {900, 1030, 1160, 1290, 1420};   /* HYDRA's letters */
    static const float BELL_F[5] = {440.0f, 587.33f, 659.26f, 739.99f, 880.0f};
    uint32_t i, ms;
#define AT(m) ((ms = (uint32_t)(m) * 441u / 10u) >= t0 && ms < t0 + n)
    if (AT(700)) {                       /* the drop: deep, falling in pitch; a bubble rising; a splash */
        iosc(150.0f, 0.55f, 0.004f, 1.8f, 0.0f, glide_to(150.0f, 52.0f, 0.25f), 52.0f, ms - t0);
        iosc(300.0f, 0.18f, 0.004f, 0.6f, 0.0f, glide_to(300.0f, 104.0f, 0.25f), 104.0f, ms - t0);
        iosc(520.0f, 0.22f, 0.001f, 0.14f, 0.15f, glide_to(520.0f, 940.0f, 0.08f), 940.0f, ms - t0);
    }
    for (i = 0; i < 5u; i++)
        if (AT(BELL_MS[i]))
            ibell(BELL_F[i], 0.2f - 0.008f * (float)i, -0.6f + 0.3f * (float)i, ms - t0);
    if (AT(2000))                        /* the glint */
        ibell(1174.66f, 0.09f, -0.4f, ms - t0);
    if (AT(2140))
        ibell(1760.0f, 0.07f, 0.45f, ms - t0);
    for (i = 0; i < 10u; i++)            /* by KOOBCeW, typed: a tiny drop each */
        if (AT(1900u + 70u * i))
            iosc(1900.0f + 140.0f * (float)((i * 7u) % 5u), 0.05f, 0.0005f, 0.035f, (float)((int)(i % 3u) - 1) * 0.5f,
                 glide_to(1900.0f, 2500.0f, 0.02f), 2600.0f + 140.0f * (float)((i * 7u) % 5u), ms - t0);
#undef AT
}

static void intro_sound(int32_t *lr, uint32_t n, float gain)
{
    static const float PAD_F[4] = {146.83f, 220.0f, 369.99f, 659.26f};   /* D, A, F#, E: open and bright */
    float bl[256], br[256], ms, pad, dpad, gk[IRV_N], lp[IRV_N];
    uint32_t i, j, k;
    if (isnd_go) {
        isnd_go = 0;
        isnd_on = 1;
        isnd_t = 0;
        isnd_fade = 1.0f;
    }
    if (!isnd_on || n > 256u)
        return;
    intro_events(isnd_t, n);
    ms = (float)isnd_t / 44.1f;          /* the chord: in from the drop, held, away with the picture */
    pad = ms < 700.0f ? 0.0f : ms < 2100.0f ? (ms - 700.0f) / 1400.0f : ms < 3600.0f ? 1.0f : fm_maxf(0.0f, 1.0f - (ms - 3600.0f) / 900.0f);
    ms += (float)n / 44.1f;
    dpad = ms < 700.0f ? 0.0f : ms < 2100.0f ? (ms - 700.0f) / 1400.0f : ms < 3600.0f ? 1.0f : fm_maxf(0.0f, 1.0f - (ms - 3600.0f) / 900.0f);
    pad = pad * pad * (3.0f - 2.0f * pad);
    dpad = (dpad * dpad * (3.0f - 2.0f * dpad) - pad) / (float)n;
    for (i = 0; i < n; i++) {
        float a = pad * 0.08f, l = 0.0f, r = 0.0f;
        for (k = 0; k < 12u; k++) {      /* three slightly apart a note: it shimmers */
            float s;
            ipad_ph[k] += PAD_F[k / 3u] * (1.0f + ((float)(k % 3u) - 1.0f) * 0.0021f) / 44100.0f;
            ipad_ph[k] -= (float)(int32_t)ipad_ph[k];
            s = fm_sinf(6.2831853f * ipad_ph[k]) * a;
            l += s * (k & 1u ? 0.6f : 1.0f);
            r += s * (k & 1u ? 1.0f : 0.6f);
        }
        bl[i] = l;
        br[i] = r;
        pad += dpad;
    }
    for (j = 0; j < NIOSC; j++) {        /* the bells, the drop, the bubbles */
        iosc_t *o = &io[j];
        float gl, gr;
        if (o->amp <= 0.0f)
            continue;
        gl = fm_sqrtf(0.5f * (1.0f - o->pan));
        gr = fm_sqrtf(0.5f * (1.0f + o->pan));
        i = 0;
        if (o->wait) {
            if (o->wait >= n) {
                o->wait -= n;
                continue;
            }
            i = o->wait;
            o->wait = 0;
        }
        for (; i < n; i++) {
            float s;
            o->env += (1.0f - o->env) * o->att;
            o->amp *= o->dec;
            o->ph += o->inc;
            o->ph -= (float)(int32_t)o->ph;
            if ((o->ginc < 1.0f && o->inc > o->lim) || (o->ginc > 1.0f && o->inc < o->lim))
                o->inc *= o->ginc;
            s = fm_sinf(6.2831853f * o->ph) * o->amp * o->env;
            bl[i] += s * gl;
            br[i] += s * gr;
        }
        if (o->amp < 1e-4f)
            o->amp = 0.0f;
    }
    for (k = 0; k < IRV_N; k++) {        /* the room: four lines, a long tail */
        gk[k] = fm_exp2f(-3.0f * 3.3219f * (float)IRV_LEN[k] / (4.5f * 44100.0f));
        lp[k] = irvl[k];
    }
    for (i = 0; i < n; i++) {
        float in = (bl[i] + br[i]) * 0.35f, d[IRV_N], sum, o;
        for (k = 0; k < IRV_N; k++) {
            d[k] = (float)IRV[k][irvi[k]] * (1.0f / 8192.0f);
            lp[k] += (d[k] - lp[k]) * 0.35f;
        }
        sum = (lp[0] + lp[1] + lp[2] + lp[3]) * 0.5f;
        for (k = 0; k < IRV_N; k++) {
            IRV[k][irvi[k]] = (int16_t)fm_clampf((in + lp[k] - sum) * gk[k] * 8192.0f, -32767.0f, 32767.0f);
            if (++irvi[k] >= IRV_LEN[k])
                irvi[k] = 0;
        }
        if (isnd_skip)                   /* touched: away in a quarter of a second */
            isnd_fade *= 0.99963f;
        o = fm_tanhf((bl[i] * 0.7f + (d[0] + d[2]) * 0.8f) * isnd_fade) * gain;
        lr[2 * i] = (int32_t)fm_clampf((float)lr[2 * i] + o, -8388607.0f, 8388607.0f);
        o = fm_tanhf((br[i] * 0.7f + (d[1] + d[3]) * 0.8f) * isnd_fade) * gain;
        lr[2 * i + 1] = (int32_t)fm_clampf((float)lr[2 * i + 1] + o, -8388607.0f, 8388607.0f);
    }
    for (k = 0; k < IRV_N; k++)
        irvl[k] = fm_flush(lp[k]);
    isnd_t += n;
    if (isnd_t > 44100u * 8u || isnd_fade < 0.001f) {   /* the tail gone: off, the room emptied */
        isnd_on = 0;
        for (j = 0; j < NIOSC; j++)
            io[j].amp = 0.0f;
        for (k = 0; k < IRV_N; k++)
            for (i = 0; i < IRV_LEN[k]; i++)
                IRV[k][i] = 0;
    }
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    static uint8_t arp_was;
    eng_params_t p;
    uint32_t i;
    p.mat = set.mat;
    for (i = 0; i < NK; i++)             /* the pages MIX .. FX 2 are the engine's controls, in its order */
        p.k[i] = (uint8_t)set.v[i];
    p.freeze = frozen;
    p.scale = (uint8_t)set.v[P_SCALE];
    if (sq.req) {                        /* PLAY, STOP from the panel */
        transport(sq.req == 1, 0);
        sq.req = 0;
    }
    if (arp_was && !sq.arp)              /* the arp off: the keys it held forgotten */
        arp_n = 0;
    arp_was = sq.arp;
    while (kqt != kqh) {                 /* the panel's keys since the last block */
        uint32_t t = kqt;
        __asm__ volatile("" ::: "memory");
        note_in(kq[t & 31u].note, kq[t & 31u].vel);
        kqt = t + 1u;
    }
    midi_in();
    if (sq.ext && (sq.ext_quiet += n) > 22050u)   /* half a second without its clock: ours again */
        sq.ext = 0;
    if (!sq.ext) {
        sq.per = 44100.0f * 60.0f / ((float)set.v[P_BPM] * 24.0f);
        while (sq.tnext < (float)n) {
            tick((uint32_t)sq.tnext);
            sq.tnext += sq.per;
        }
        sq.tnext -= (float)n;
    }
    sq.since += (float)n;
    sq.bpm = 44100.0f * 60.0f / (sq.per * 24.0f);
    sq.frac = sq.play && sq.tick ? ((float)((sq.tick - 1u) % 6u) + fm_minf(1.0f, sq.since / sq.per)) / 6.0f : 0.0f;
    sq.aph = ((float)((sq.atick + ARP_TICKS[set.v[P_RATE]] - 1u) % ARP_TICKS[set.v[P_RATE]]) + fm_minf(1.0f, sq.since / sq.per))
             / (float)ARP_TICKS[set.v[P_RATE]];
    p.bpm = sq.bpm;
    p.beat = ((float)sq.atick + fm_minf(1.0f, sq.since / sq.per)) / 24.0f;
    eng_render(lr, n, (float)master_q12 / 4096.0f * 8300000.0f, &p);
    intro_sound(lr, n, (float)master_q12 / 4096.0f * 8300000.0f);
}

void app_panic(void) { eng_post_panic(); }

/* --------------------------------------------------------------- settings --- */
static void settings_defaults(void)
{
    set.magic = SET_MAGIC;
    set.octave = 0;
    set.mat = 0;
    set.page = PG_MIX;
    for (uint32_t i = 0; i < NPAR; i++)
        set.v[i] = PAR[i].def;
}

static void pat_clear(pattern_t *p)
{
    uint32_t s, j;
    for (s = 0; s < NSTEP; s++)
        for (j = 0; j < NSLOT; j++)
            p->st[s][j].note = 0;
}

/* the factory's patterns, the demos (1..4; 5..8 empty), dark: D minor, its flat second now and then (phrygian), low
 * and sparse. A slow heavy groove (HONEY, MUD, BUCKET), a creeping melody (HONEY, GLASS, CAVE), four low chords of two
 * bars each (DEEP, OOZE, LAVA, SURF), drops at random (CAVE, REEF, ICE, with the delay) */
static const struct { uint8_t pat, step, note, vel, len; } DEMO[] = {
    {0, 0, 38, 120, 2}, {0, 6, 38, 100, 1}, {0, 11, 38, 112, 2}, {0, 4, 53, 90, 1},  {0, 12, 53, 100, 1},
    {0, 14, 45, 60, 1}, {0, 3, 82, 40, 1},  {0, 9, 82, 45, 1},   {0, 15, 86, 35, 1},
    {1, 0, 62, 95, 3},  {1, 3, 65, 75, 1},  {1, 4, 63, 85, 2},   {1, 6, 62, 80, 2},  {1, 8, 57, 100, 4},
    {1, 12, 60, 70, 1}, {1, 13, 58, 85, 3},
    {2, 0, 38, 95, 8},  {2, 0, 45, 80, 8},  {2, 0, 53, 70, 8},   {2, 8, 34, 95, 8},  {2, 8, 41, 80, 8},
    {2, 8, 50, 70, 8},  {2, 16, 43, 95, 8}, {2, 16, 50, 80, 8},  {2, 16, 58, 70, 8}, {2, 24, 45, 95, 8},
    {2, 24, 52, 80, 8}, {2, 24, 55, 70, 8},
    {3, 0, 74, 85, 1},  {3, 3, 77, 65, 1},  {3, 5, 69, 75, 2},   {3, 9, 72, 70, 1},  {3, 11, 75, 60, 1},
    {3, 14, 62, 90, 2},
};
static const uint8_t DEMO_LEN[4] = {16, 16, 32, 16}, DEMO_CH[4] = {100, 100, 100, 60};

static void pat_factory(uint32_t i)
{
    uint32_t k, j;
    pat[i].len = i < 4u ? DEMO_LEN[i] : PAR[P_LEN].def;
    pat[i].trsp = PAR[P_TRSP].def;
    pat[i].chance = i < 4u ? DEMO_CH[i] : PAR[P_SCH].def;
    pat_clear(&pat[i]);
    for (k = 0; k < sizeof DEMO / sizeof DEMO[0]; k++)
        if (DEMO[k].pat == i) {
            snote_t *e = pat[i].st[DEMO[k].step];
            for (j = 0; j < NSLOT - 1u && e[j].note; j++)
                ;
            e[j].note = DEMO[k].note;
            e[j].vel = DEMO[k].vel;
            e[j].len = DEMO[k].len;
        }
}

static void settings_load(void)
{
    uint32_t i;
    int ok = plat_store_load(OBJ_SETTINGS, &set, sizeof set) == (int)sizeof set && set.magic == SET_MAGIC
             && set.octave >= -2 && set.octave <= 2 && set.mat < NMAT && set.page < NPG;
    for (i = 0; ok && i < NPAR; i++)
        ok = set.v[i] >= PAR[i].lo && set.v[i] <= PAR[i].hi;
    if (!ok)
        settings_defaults();
    for (i = 0; i < 2u; i++)             /* the patterns, four an object; one that does not read right: empty */
        if (plat_store_load(OBJ_PAT0 + i, &pat[i * 4u], 4u * sizeof pat[0]) != (int)(4u * sizeof pat[0]))
            pat[i * 4u].len = pat[i * 4u + 1u].len = pat[i * 4u + 2u].len = pat[i * 4u + 3u].len = 0;
    for (i = 0; i < NPAT; i++) {
        uint32_t st, j;
        int ok = pat[i].len >= 1 && pat[i].len <= NSTEP && pat[i].trsp >= -12 && pat[i].trsp <= 12 && pat[i].chance >= 0
                 && pat[i].chance <= 100;
        for (st = 0; ok && st < NSTEP; st++)
            for (j = 0; j < NSLOT; j++)
                ok = ok && pat[i].st[st][j].note < 128u && pat[i].st[st][j].len >= (pat[i].st[st][j].note ? 1u : 0u);
        if (!ok)
            pat_factory(i);
    }
    sq.cur = (uint8_t)set.v[P_PAT];
}

static int settings_save(void)           /* the settings and the patterns */
{
    return plat_store_save(OBJ_SETTINGS, &set, sizeof set) | plat_store_save(OBJ_PAT0, &pat[0], 4u * sizeof pat[0])
           | plat_store_save(OBJ_PAT1, &pat[4], 4u * sizeof pat[0]);
}

void app_init(void)
{
    eng_init();
    settings_load();
}

/* --------------------------------------------------------------------- UI --- */
static struct {
    char msg[2][24];
    uint32_t msg_until;
    uint32_t keys, btn;
    uint8_t prs[NKEYS];
    int8_t knob_lit;                     /* the parameter turned last (P_*): lit for a moment */
    uint32_t knob_at;
    uint8_t redraw, still;
    uint32_t frame, jump_at;             /* frames drawn; when the drop last jumped */
    uint8_t intro, touched;              /* the boot's intro playing; a key, button or knob since */
    uint32_t intro_t0;
    uint32_t rec_at;                     /* when REC went down (held 2 s: the pattern cleared) */
    int8_t rec_left;                     /* the countdown's seconds shown; -1: none */
} ui = {.knob_lit = -1, .rec_left = -1};

static uint32_t text_len(const char *s)
{
    uint32_t n = 0;
    while (s[n])
        n++;
    return n;
}

static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}

static void int_text(int32_t v, char *b)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    if (v < 0)
        *b++ = '-';
    while (n)
        *b++ = t[--n];
    *b = 0;
}

void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[48];
    for (i = 0; i < 23u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1100u;
    ui.redraw = 1;
    if (ann_on()) {
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) {
            text_cat(t, " ");
            text_cat(t, ui.msg[1]);
        }
        ann_say(t, 0, ANN_NOW);
    }
}

static void par_text(int i, char *t)     /* a value as it is heard: ms or s for times, %, a name, the filter's side */
{
    const par_t *q = &PAR[i];
    int32_t v = *pref(i);
    uint32_t ms, n;
    t[0] = 0;
    switch (q->kind) {
    case V_MS:
        ms = env_ms(i - P_ATK);
        if (ms < 1000u) {
            int_text((int32_t)ms, t);
            text_cat(t, "MS");
        } else {
            int_text((int32_t)(ms / 1000u), t);
            n = text_len(t);
            t[n] = '.';
            t[n + 1] = (char)('0' + ms / 100u % 10u);
            t[n + 2] = 'S';
            t[n + 3] = 0;
        }
        break;
    case V_LIST:
        text_cat(t, q->list[v]);
        break;
    case V_FILT:                         /* the middle off, low-pass to the left, high-pass to the right */
        if (v == 50)
            text_cat(t, "OFF");
        else {
            text_cat(t, v < 50 ? "LP" : "HP");
            int_text(v < 50 ? (50 - v) * 2 : (v - 50) * 2, t + 2);
        }
        break;
    case V_SIGN:
        if (v > 0)
            text_cat(t, "+");
        int_text(v, t + text_len(t));
        break;
    case V_CHAN:
        if (v)
            int_text(v, t);
        else
            text_cat(t, "ALL");
        break;
    case V_PAT:                          /* the one playing, and the one waiting for the round's end */
        if (sq.play && sq.cur != v) {
            int_text(sq.cur + 1, t);
            text_cat(t, ">");
            int_text(v + 1, t + text_len(t));
        } else {
            int_text(v + 1, t);
        }
        break;
    default:
        int_text(v, t);
        if (q->kind == V_PCT)
            text_cat(t, "%");
    }
}

static void knob_turn(int i, int32_t e)
{
    char t[12];
    int16_t *v = pref(i);
    *v = (int16_t)clamp((int32_t)*v + PAR[i].step * e, PAR[i].lo, PAR[i].hi);
    if (i == P_PAT && !sq.play)
        sq.cur = (uint8_t)*v;
    set_dirty = 1;
    ui.knob_lit = (int8_t)i;
    ui.knob_at = plat_ms();
    ui.redraw = 1;
    par_text(i, t);
    app_say(PAR[i].name, t);
}

static void speak(void)                  /* a screen reader that starts listening hears the whole state */
{
    char t[128], v[12];
    uint32_t i;
    if (ann_on() && ann_where()) {
        t[0] = 0;
        text_cat(t, APP_NAME ". ");
        text_cat(t, MAT_NAME[set.mat]);
        text_cat(t, ". ");
        text_cat(t, PG_NAME[set.page]);
        for (i = 0; i < 4u; i++) {
            text_cat(t, ". ");
            text_cat(t, PAR[set.page * 4u + i].name);
            text_cat(t, " ");
            par_text((int)(set.page * 4u + i), v);
            text_cat(t, v);
        }
        if (frozen)
            text_cat(t, ". FROZEN");
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

/* ---------------------------------------------------------------- transport --- */
static int pat_notes(const pattern_t *p) /* the notes in it */
{
    int n = 0, s, j;
    for (s = 0; s < NSTEP; s++)
        for (j = 0; j < NSLOT; j++)
            n += p->st[s][j].note != 0;
    return n;
}

static int step_on(const pattern_t *p, int s)
{
    int j;
    for (j = 0; j < NSLOT; j++)
        if (p->st[s][j].note)
            return 1;
    return 0;
}

static void rec_hold(uint32_t btn, uint32_t now)   /* REC held: a countdown, then the pattern cleared */
{
    int32_t left;
    if (!(btn >> B_REC & 1u) || ui.rec_left == 0) {
        if (!(btn >> B_REC & 1u))
            ui.rec_left = -1;
        return;
    }
    left = 2 - (int32_t)(now - ui.rec_at) / 1000;
    if (now - ui.rec_at < 400u || left == ui.rec_left)
        return;
    ui.rec_left = (int8_t)(left < 0 ? 0 : left);
    if (left > 0) {
        char t[4] = {(char)('0' + left), 0};
        app_say("CLEAR", t);
    } else {
        pat_clear(&pat[set.v[P_PAT]]);
        sq.rec ^= 1u;                    /* (the press had flipped it: a hold only clears) */
        app_say("PATTERN", "CLEARED");
    }
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k;
    int32_t e;
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {        /* key 0 is F3 (MIDI 53) */
        uint32_t bit = 1u << k, v;
        int32_t note = 53 + (int32_t)k + 12 * set.octave;
        if ((keys & bit) && !(ui.keys & bit)) {
            v = touch_vel(k);
            ui.prs[k] = 0;
            eng_pour[note] = 0.0f;
            key_post(note, v);
            plat_midi_send(0x09u | 0x90u << 8 | (uint32_t)note << 16 | v << 24, TO_USB);
        } else if (!(keys & bit) && (ui.keys & bit)) {
            eng_pour[note] = 0.0f;
            key_post(note, 0);
            plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)note << 16, TO_USB);
        } else if ((keys & bit) && touch_pressure(k) != ui.prs[k]) {   /* pressure: pouring */
            ui.prs[k] = touch_pressure(k);
            eng_pour[note] = (float)ui.prs[k] / 127.0f;
            plat_midi_send(0x0Au | 0xA0u << 8 | (uint32_t)note << 16 | (uint32_t)ui.prs[k] << 24, TO_USB);
        }
    }
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (ui.btn & bit))
            continue;
        if (k == B_OCTDN || k == B_OCTUP) {
            int32_t o = clamp(set.octave + (k == B_OCTUP ? 1 : -1), -2, 2);
            char t[4] = {o < 0 ? '-' : '+', (char)('0' + (o < 0 ? -o : o)), 0};
            if (o != set.octave) {
                uint32_t j;
                for (j = 0; j < NKEYS; j++)  /* a key held across the change would not find its note off */
                    if (keys >> j & 1u)
                        key_post(53 + (int32_t)j + 12 * set.octave, 0);
                set.octave = (int8_t)o;
                set_dirty = 1;
                keys = 0;                    /* (held keys drop again in the new octave) */
            }
            app_say("OCTAVE", t);
        } else if (k == B_HOME || k == B_ENV || k == B_EDIT || k == B_LFO || k == B_FX || k == B_GLO || k == B_SEQ
                   || k == B_ARP) {
            uint32_t p = 0;
            while (PG_BTN[p] != k)
                p++;
            if (k == B_FX && set.page == PG_FX)   /* FX again: its details, and back */
                p = PG_FX2;
            if (k == B_ARP) {                     /* ARP: on and off at a touch, its page with it */
                sq.arp ^= 1u;
                app_say("ARP", sq.arp ? "ON" : "OFF");
            } else {
                app_say(PG_NAME[p], "");
            }
            set.page = (uint8_t)p;
            set_dirty = 1;
            ui.redraw = 1;
        } else if (k == B_SEL) {
            frozen ^= 1u;
            app_say(frozen ? "FROZEN" : "FLOWING", "");
        } else if (k == B_PLAY) {
            sq.req = sq.play ? 2 : 1;
            app_say(sq.play ? "STOP" : "PLAY", "");
        } else if (k == B_REC) {                  /* REC from a stop: playing and recording at once */
            ui.rec_at = plat_ms();
            ui.rec_left = -1;
            sq.rec ^= 1u;
            if (sq.rec && !sq.play)
                sq.req = 1;
            app_say("REC", sq.rec ? "ON" : "OFF");
        } else if (k == B_SAVE) {
            if (settings_save() == 0) {
                set_dirty = 0;
                app_say("SAVED", "");
            } else {
                app_say("SAVE", "FAILED");
            }
        }
    }
    if ((keys & ~ui.keys) || (btn & ~ui.btn))
        ui.touched = 1;
    for (k = 0; k < NE; k++) {
        if ((e = plat_enc((int)k)) == 0)
            continue;
        ui.touched = 1;
        if (k == EN_PRESET) {
            set.mat = (uint8_t)((set.mat + NMAT + (e > 0 ? 1 : -1)) % NMAT);
            set_dirty = 1;
            app_say(MAT_NAME[set.mat], FAM_NAME[MAT_FAM[set.mat]]);
        } else if (k == EN_ALGO) {           /* a family on: its first scene */
            uint32_t f = (MAT_FAM[set.mat] + NFAM + (e > 0 ? 1u : NFAM - 1u)) % NFAM, m = 0;
            while (MAT_FAM[m] != f)
                m++;
            set.mat = (uint8_t)m;
            set_dirty = 1;
            app_say(FAM_NAME[f], MAT_NAME[m]);
        } else if (k == EN_SELECT) {
            eng_post_tilt((float)e * 1.0f);  /* a push: the liquid swings, hits the walls, comes back */
        } else {
            knob_turn((int)(set.page * 4u + (k - EN_K1)), e);
        }
    }
    rec_hold(btn, plat_ms());
    if (btn != ui.btn)
        ui.redraw = 1;
    ui.keys = keys;
    ui.btn = btn;
    plat_glow(1);
    {
        uint32_t led = btn | (set_dirty ? 1u << B_SAVE : 0u) | (frozen ? 1u << B_SEL : 0u) | (sq.arp ? 1u << B_ARP : 0u)
                       | (sq.play ? 1u << B_PLAY : 0u) | (sq.rec ? 1u << B_REC : 0u);
        if (set.page != PG_ARP)
            led |= 1u << PG_BTN[set.page];
        if (set.v[P_DRIVE] || set.v[P_FILT] != 50 || set.v[P_DELAY])   /* FX lit: an effect on */
            led |= 1u << B_FX;
        plat_leds(led, keys);
    }
}

void app_input_only(void) { input(); }

/* --------------------------------------------------------------- drawing --- */
/* the look: an 8-bit game. A 3x5 pixel font drawn big, the tank in 4-pixel cells with ordered dither for depth, a few
 * colours a family, the knobs as segmented bars, and a drop that lives on the surface */

/* the font: 3x5, a glyph's 15 bits row by row, the top-left first */
static const char PXF_CH[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.%-+/:!>bye";
static const uint16_t PXF[] = {
    0x2BED, 0x6BAE, 0x3923, 0x6B6E, 0x79A7, 0x79A4, 0x396B, 0x5BED, 0x7497, 0x126A, 0x5BAD, 0x4927,
    0x5FED, 0x6B6D, 0x2B6A, 0x6BA4, 0x2B73, 0x6BAD, 0x388E, 0x7492, 0x5B6F, 0x5B6A, 0x5BFD, 0x5AAD,
    0x5A92, 0x72A7, 0x7B6F, 0x2C97, 0x62A7, 0x628E, 0x5BC9, 0x798E, 0x39EF, 0x7292, 0x7BEF, 0x7BCE,
    0x0002, 0x52A5, 0x01C0, 0x05D0, 0x12A4, 0x0410, 0x2482, 0x4454,
    0x49AE, 0x0B5E, 0x07E3,                  /* b y e: lower case, for "by KOOBCeW" */
};

static int32_t px_text(int32_t x, int32_t y, const char *s, int32_t sc, uint16_t c)   /* the end's x */
{
    for (; *s; s++) {
        char ch = *s;
        uint32_t g;
        int32_t r, k;
        for (g = 0; PXF_CH[g] && PXF_CH[g] != ch; g++)
            ;
        if (!PXF_CH[g] && ch >= 'a' && ch <= 'z')   /* (a lower case without its own glyph: the capital) */
            for (ch = (char)(ch - 32), g = 0; PXF_CH[g] && PXF_CH[g] != ch; g++)
                ;
        if (PXF_CH[g])
            for (r = 0; r < 5; r++)
                for (k = 0; k < 3; k++)
                    if (PXF[g] >> (14 - r * 3 - k) & 1u)
                        cv_rect(x + k * sc, y + r * sc, sc, sc, c);
        x += 4 * sc;
    }
    return x - sc;
}

static int32_t px_w(const char *s, int32_t sc) { return (int32_t)text_len(s) * 4 * sc - sc; }

static void px_shadow(int32_t x, int32_t y, const char *s, int32_t sc, uint16_t c)   /* with a hard drop shadow */
{
    px_text(x + sc / 2 + 1, y + sc / 2 + 1, s, sc, RGB(0, 0, 0));
    px_text(x, y, s, sc, c);
}

/* each family's colours: deep, mid, light (the surface), the accent */
static const uint16_t FCOL[NFAM][4] = {
    {RGB(16, 24, 80), RGB(32, 96, 200), RGB(128, 208, 255), RGB(128, 208, 255)},    /* DROPS */
    {RGB(24, 28, 48), RGB(70, 90, 120), RGB(190, 210, 230), RGB(190, 210, 230)},    /* RAIN */
    {RGB(0, 48, 64), RGB(0, 140, 150), RGB(120, 240, 220), RGB(120, 240, 220)},     /* FLOW */
    {RGB(8, 24, 72), RGB(16, 88, 168), RGB(240, 240, 255), RGB(80, 200, 255)},     /* SEA */
    {RGB(36, 36, 56), RGB(100, 120, 150), RGB(230, 240, 255), RGB(255, 200, 80)},   /* VESSEL */
    {RGB(80, 30, 10), RGB(200, 110, 20), RGB(255, 230, 120), RGB(255, 200, 40)},    /* FIZZ */
    {RGB(40, 24, 12), RGB(110, 70, 36), RGB(210, 160, 90), RGB(210, 160, 90)},      /* THICK */
    {RGB(4, 4, 24), RGB(16, 32, 96), RGB(60, 120, 220), RGB(60, 200, 255)},        /* DEEP */
};
#define SKY RGB(6, 6, 18)
#define DIMC RGB(40, 40, 60)
#define ICE RGB(220, 240, 255)

#define PX 4                             /* the tank's pixel */
#define GW (240 / PX)
#define GH (144 / PX)
#define TANK_H 144
#define REST 46                          /* the surface at rest, in screen pixels from the tank's top */
#define BRICK_Y 30                       /* SEQ's bricks */
static int32_t gs[GW];                   /* the surface's cell, by column */

static void cell(int32_t x, int32_t y, uint16_t c) { cv_rect(x * PX, y * PX, PX, PX, c); }

/* the drop: 8x8, scaled 3; eyes open, blinking, or shut (asleep, when nothing moves) */
static void draw_drop(int32_t x, int32_t y, uint16_t body, int eyes)
{
    static const uint8_t M[8] = {0x18, 0x3C, 0x7E, 0x7E, 0xFF, 0xFF, 0x7E, 0x3C};
    int32_t r, k;
    for (r = 0; r < 8; r++)
        for (k = 0; k < 8; k++)
            if (M[r] >> (7 - k) & 1u)
                cv_rect(x + k * 3, y + r * 3, 3, 3, body);
    cv_rect(x + 2 * 3, y + 2 * 3, 3, 3, C_WHITE);   /* the shine */
    if (eyes) {
        cv_rect(x + 2 * 3, y + 4 * 3, 3, 3, C_BLACK);
        cv_rect(x + 5 * 3, y + 4 * 3, 3, 3, C_BLACK);
    } else {
        cv_rect(x + 2 * 3, y + 4 * 3 + 2, 3, 1, C_BLACK);
        cv_rect(x + 5 * 3, y + 4 * 3 + 2, 3, 1, C_BLACK);
    }
}

/* the tank: the pool's surface across the width (the slosh tilting it), the depth dithered under it, the keys held
 * as streams of falling drops, the bubbles rising, a splash where a drop lands, and the drop riding it all */
static void draw_tank(int asleep)
{
    const uint16_t *fc = FCOL[MAT_FAM[set.mat]];
    uint16_t top = frozen ? ICE : fc[2];
    float h[NP], sl = eng_view.slosh;
    uint32_t now = plat_ms(), fr = ui.frame;
    int32_t x, y, i, held = 0;
    for (i = 0; i < NP; i++)
        h[i] = eng_view.h[i] - sl * ((float)i / (float)(NP - 1) - 0.5f) * 1.6f;   /* (the tilt drawn as a tilt) */
    cv_begin(240, TANK_H, SKY);
    for (i = 0; i < 24; i++) {           /* the stars, where they always are */
        uint32_t hsh = (uint32_t)i * 2654435761u;
        cv_rect((int32_t)(hsh % 236u), (int32_t)(hsh >> 8 & 31u), 2, 2, (i + (int32_t)(now >> 9)) % 7 ? DIMC : fc[3]);
    }
    for (x = 0; x < GW; x++) {
        float fx = (float)x * (float)(NP - 1) / (float)(GW - 1), t = fx - fm_floorf(fx);
        int32_t c = (int32_t)fx, c1 = c + 1 < NP ? c + 1 : c, sy;
        float hv = h[c] + (h[c1] - h[c]) * t;
        sy = REST - (int32_t)(hv * 13.0f) - (int32_t)(sl * (float)(x * PX - 120) * 0.16f);
        gs[x] = sy = clamp(sy / PX, 2, GH - 3);
    }
    for (x = 0; x < GW; x++) {
        int32_t sy = gs[x], d0 = sy + 1 + (GH - sy) / 4, d1 = d0 + 3;
        int crest = (x == 0 || gs[x - 1] >= sy) && (x == GW - 1 || gs[x + 1] >= sy) && (x && gs[x - 1] > sy);
        cell(x, sy, crest ? C_WHITE : top);
        cv_rect(x * PX, (sy + 1) * PX, PX, (d0 - sy - 1) * PX, fc[1]);
        for (y = d0; y < d1 && y < GH; y++)   /* the ordered dither between the body and the deep */
            cell(x, y, ((x + y) & 1) ? fc[1] : fc[0]);
        if (d1 < GH)
            cv_rect(x * PX, d1 * PX, PX, (GH - d1) * PX, fc[0]);
        if (frozen && (x * 7) % 5 == 0)  /* frost */
            cell(x, sy + 1, ICE);
    }
    {
        int32_t hx[NV], n = 0, a, b;
        for (i = 0; i < NV; i++)             /* the keys held, low to high */
            if (eng_view.voice[i].note >= 0) {
                int32_t gx = clamp((eng_view.voice[i].note - 29) * GW / 72, 1, GW - 2);
                for (a = n++; a > 0 && hx[a - 1] > gx; a--)
                    hx[a] = hx[a - 1];
                hx[a] = gx;
            }
        held = n;
        if (sq.arp) {                        /* the arp: its last notes falling, landing as they sound */
            float f = fm_minf(1.0f, sq.aph / 0.35f);
            for (b = 0; b < 4; b++) {
                int nt = sq.arp_last[b];
                int32_t gx;
                if (nt < 0 || f >= 1.0f)
                    continue;
                gx = clamp((nt - 29) * GW / 72, 1, GW - 2);
                y = (int32_t)(f * f * (float)gs[gx]);
                cv_rect(gx * PX - 2, y * PX, 2 * PX, 2 * PX, C_WHITE);
            }
        } else {
            for (b = 0; b < n; b++)          /* a held key: a stream of drops falling to the surface */
                for (y = (int32_t)(fr % 5u); y < gs[hx[b]]; y += 5)
                    cv_rect(hx[b] * PX, y * PX, PX * 2 - 1, 2 * PX, top);
        }
    }
    for (i = 0; i < NBUB; i++) {         /* the bubbles: from the bottom to the surface as they die away */
        float sz = eng_view.bub[i].size, r = eng_view.bub[i].rise;
        int32_t gx, gy;
        if (sz <= 0.0f)
            continue;
        gx = clamp((120 + (int32_t)(eng_view.bub[i].x * 100.0f) + (int32_t)(fm_sinf(r * 9.0f + (float)i) * 4.0f)) / PX, 1, GW - 2);
        gy = GH - 2 - (int32_t)(fm_sqrtf(r) * (float)(GH - 3 - gs[gx]));
        if (gy <= gs[gx])
            continue;
        if (sz < 3.0f)
            cell(gx, gy, top);
        else {                           /* a big one: a ring of four cells */
            cell(gx, gy - 1, top);
            cell(gx - 1, gy, top);
            cell(gx + 1, gy, top);
            cell(gx, gy + 1, top);
        }
    }
    for (i = 0; i < NIMP; i++) {         /* the impacts: a splash where a drop lands, falling back */
        float l = eng_view.imp[i].life;
        int32_t gx, gy, hh, sp;
        if (l < 0.05f)
            continue;
        gx = clamp((120 + (int32_t)(eng_view.imp[i].x * 100.0f)) / PX, 3, GW - 4);
        gy = gs[gx];
        hh = (int32_t)(l * 5.0f);
        sp = 1 + (int32_t)((1.0f - l) * 3.0f);
        cell(gx, gy - 1 - hh, C_WHITE);
        cell(gx - sp, gy - 1 - hh / 2, top);
        cell(gx + sp, gy - 1 - hh / 2, top);
    }
    if (set.page == PG_SEQ) {            /* SEQ: the pattern as a row of bricks, the drop hopping along it */
        const pattern_t *p = &pat[sq.cur];
        int32_t w = sq.play ? sq.step / 16 : 0, nw = (p->len + 15) / 16, s;
        for (i = 0; i < 16; i++) {
            uint16_t c;
            s = w * 16 + i;
            if (s >= p->len) {
                cv_rect(i * 15 + 1, BRICK_Y + 6, 13, 2, DIMC);
                continue;
            }
            c = sq.play && s == sq.step ? (sq.rec ? RGB(230, 50, 50) : C_WHITE)
                : step_on(p, s) ? fc[3] : (i & 3) == 0 ? fc[1] : DIMC;
            cv_rect(i * 15 + 1, BRICK_Y, 13, 6, c);
            cv_rect(i * 15 + 1, BRICK_Y + 6, 13, 2, fc[0]);
            if (step_on(p, s) && !(sq.play && s == sq.step))
                cv_rect(i * 15 + 6, BRICK_Y + 2, 3, 2, C_WHITE);   /* a note: a coin in the brick */
        }
        for (i = 0; nw > 1 && i < nw; i++)   /* which 16 of the length */
            cv_rect(120 - nw * 5 + i * 10, BRICK_Y + 11, 6, 2, i == w ? C_WHITE : DIMC);
    }
    {                                    /* the drop: rides the surface, swings with the slosh, jumps on a key */
        static int last_held;
        int32_t mx = clamp(108 + (int32_t)(sl * 50.0f), 4, 212), my, jt;
        if (held > last_held)
            ui.jump_at = now;
        last_held = held;
        my = gs[(mx + 12) / PX] * PX - 18 + (asleep ? 2 : (int32_t)(fr >> 2 & 1u));
        jt = (int32_t)(now - ui.jump_at);
        if (jt < 360)
            my -= jt * (360 - jt) * 24 / (180 * 180);
        if (set.page == PG_SEQ && sq.play) {   /* on the bricks: a hop a step */
            float f = sq.frac;
            mx = clamp((sq.step % 16) * 15 - 4, 0, 216);
            my = BRICK_Y - 24 - (int32_t)(f * (1.0f - f) * 4.0f * 9.0f);
        }
        draw_drop(mx, my, frozen ? ICE : fc[2], !asleep && (now / 100u) % 31u != 0);
    }
    cv_blit(0, 36);
}

static int still(void)                   /* nothing moves: the tank need not be drawn again */
{
    uint32_t i;
    float m = fm_fabsf(eng_view.slosh);
    for (i = 0; i < NP; i++)
        m = fm_maxf(m, fm_fabsf(eng_view.h[i]));
    return m < 0.02f && !eng_bubbles() && !eng_voices() && !eng_impacts() && !sq.play && !sq.arp;
}

static void draw_transport(int32_t x, int32_t y)   /* an 8x8 sign: a square, a triangle, a dot */
{
    static const uint8_t DOT[8] = {4, 6, 8, 8, 8, 8, 6, 4};
    int32_t r;
    for (r = 0; r < 8; r++) {
        if (sq.rec)
            cv_rect(x + (8 - DOT[r]) / 2, y + r, DOT[r], 1, (sq.step & 2) ? RGB(120, 20, 20) : RGB(240, 50, 50));
        else if (sq.play)
            cv_rect(x, y + r, (r < 4 ? r : 7 - r) * 2 + 2, 1, RGB(80, 220, 100));
        else
            cv_rect(x, y + r, 8, 1, C_GRAY);
    }
}

static void draw_head(void)
{
    const uint16_t *fc = FCOL[MAT_FAM[set.mat]];
    char t[48];
    uint32_t m, n = 0, k = 0;
    int32_t x;
    cv_begin(240, 34, C_BLACK);
    if (plat_ms() < ui.msg_until) {
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        x = px_w(t, 3) + 12;
        if (x + px_w(ui.msg[1], 3) <= 232) {
            px_shadow(6, 9, ui.msg[0], 3, C_WHITE);
            px_shadow(6 + x, 9, ui.msg[1], 3, fc[3]);
        } else {
            px_shadow(6, 12, ui.msg[0], 2, C_WHITE);
            px_shadow(6 + px_w(ui.msg[0], 2) + 8, 12, ui.msg[1], 2, fc[3]);
        }
    } else {
        px_shadow(6, 3, MAT_NAME[set.mat], 3, fc[3]);
        for (m = 0; m < NMAT; m++)       /* which of its family's */
            if (MAT_FAM[m] == MAT_FAM[set.mat]) {
                n++;
                if (m <= set.mat)
                    k++;
            }
        t[0] = 0;
        text_cat(t, FAM_NAME[MAT_FAM[set.mat]]);
        text_cat(t, " ");
        int_text((int32_t)k, t + text_len(t));
        text_cat(t, "/");
        int_text((int32_t)n, t + text_len(t));
        x = px_text(6, 23, t, 2, C_GRAY);
        if (frozen)
            px_text(x + 8, 23, "FROZEN", 2, ICE);
        t[0] = 0;
        if (set.page == PG_GLO) {        /* GLO: the render's load (on the device, how much room the liquid has) */
            text_cat(t, "CPU");
            int_text((int32_t)plat_cpu_pct(), t + 3);
            text_cat(t, "%");
        } else {
            text_cat(t, "OCT");
            t[3] = set.octave < 0 ? '-' : '+';
            t[4] = (char)('0' + (set.octave < 0 ? -set.octave : set.octave));
            t[5] = 0;
        }
        px_text(234 - px_w(t, 2), 23, t, 2, C_GRAY);
        int_text(sq.ext ? (int32_t)(sq.bpm + 0.5f) : set.v[P_BPM], t);   /* the transport; the tempo (the computer's: the accent) */
        x = 234 - px_w(t, 2);
        px_text(x, 4, t, 2, sq.ext ? fc[3] : sq.play ? C_WHITE : C_GRAY);
        draw_transport(x - 14, 5);
    }
    for (x = 0; x < 240; x += 4)         /* a dotted line under it */
        cv_rect(x, 33, 2, 1, fc[1]);
    cv_blit(0, 0);
}

/* the page: a tab for each; its four knobs as segmented bars with their values */
static void draw_page(void)
{
    const uint16_t *fc = FCOL[MAT_FAM[set.mat]];
    uint32_t p, i, now = plat_ms();
    int32_t x = 4;
    char t[12];
    cv_begin(240, 58, C_BLACK);
    for (p = 0; p < NPG; p++) {          /* the tabs: the page's name in full, the others two letters */
        int on = p == set.page || (p == PG_FX && set.page == PG_FX2);
        const char *s = on ? PG_NAME[set.page] : PG_TAB[p];
        int32_t w = px_w(s, 2) + 6;
        if (p == PG_FX2)
            continue;
        if (on)
            cv_rect(x, 1, w, 14, fc[3]);
        px_text(x + 3, 3, s, 2, on ? C_BLACK : (p == PG_ARP && sq.arp ? fc[3] : C_GRAY));
        x += w + 3;
    }
    for (i = 0; i < 4u; i++) {
        int ki = (int)(set.page * 4u + i), lit = ui.knob_lit == ki && now - ui.knob_at < 900u, s;
        const par_t *q = &PAR[ki];
        int32_t cx = 4 + (int32_t)i * 59, on = ((*pref(ki) - q->lo) * 10 + (q->hi - q->lo) / 2) / (q->hi - q->lo);
        px_text(cx, 20, q->sh, 2, lit ? C_WHITE : C_GRAY);
        if (q->kind == V_FILT)           /* from the middle out */
            for (s = 0; s < 10; s++)
                cv_rect(cx + s * 5, 32, 4, 8, (on < 5 ? s >= on && s < 5 : s >= 5 && s < on) ? (lit ? C_WHITE : fc[3]) : DIMC);
        else
            for (s = 0; s < 10; s++)
                cv_rect(cx + s * 5, 32, 4, 8, s < on ? (lit ? C_WHITE : fc[3]) : DIMC);
        par_text(ki, t);
        px_text(cx, 45, t, 2, lit ? C_WHITE : fc[2]);
    }
    cv_blit(0, 182);
}

/* the intro at power-on, 4.1 s (any touch ends it): a drop falls into the dark, rings open on the water, HYDRA rises out
 * of it with its reflection, a glint runs across, "by KOOBCeW" types itself in, and it all dithers away to black */
#define INTRO_MS 4100u
#define WL 132                                   /* the waterline */
static float ease(float x) { x = fm_clampf(x, 0.0f, 1.0f); return 1.0f - (1.0f - x) * (1.0f - x) * (1.0f - x); }

static void intro_band(int32_t y0, uint32_t t)  /* the rows y0 .. y0+119, drawn in the screen's coordinates */
{
    static const uint8_t BAYER[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    static const char *const TITLE = "HYDRA", *const BY = "by KOOBCeW";
    const uint16_t DEEP = RGB(4, 10, 34), MID = RGB(20, 70, 150), CY = RGB(80, 200, 255);
    int32_t x, y, i, r;
    float ft = (float)t;
    cv_begin(240, 120, C_BLACK);
    cv_oy = -y0;
    if (t > 150u)                                /* the deep under the line, coming up from the dark */
        for (y = WL; y < 240; y += 4)
            for (x = 0; x < 240; x += 4) {
                int lvl = (int)(ease((ft - 150.0f) / 900.0f) * 16.0f * (1.0f - (float)(y - WL) / 140.0f));
                if (BAYER[((y >> 2) & 3) * 4 + ((x >> 2) & 3)] < lvl)
                    cv_rect(x, y, 4, 4, DEEP);
            }
    if (t > 300u)                                /* the line itself, a dotted glow */
        for (x = 0; x < 240; x += 4)
            cv_rect(x, WL, 2, 1, (x / 4 + (int32_t)(t / 60u)) % 9 ? MID : CY);
    if (t < 700u) {                              /* the drop, falling */
        y = (int32_t)(ft / 700.0f * ft / 700.0f * (float)(WL - 10));
        cv_rect(118, y, 4, 8, C_WHITE);
        cv_rect(119, y - 6, 2, 4, MID);
    }
    for (i = 0; i < 3; i++) {                    /* the rings: flat ellipses on the water, wider and dimmer */
        float a = (ft - 700.0f - (float)i * 220.0f) / 1600.0f, rx, ry;
        uint16_t c;
        if (a <= 0.0f || a >= 1.0f)
            continue;
        rx = 8.0f + ease(a) * 150.0f;
        ry = rx * 0.18f;
        c = a < 0.3f ? C_WHITE : a < 0.65f ? CY : MID;
        for (r = 0; r < 64; r++) {
            float an = (float)r * (6.2831853f / 64.0f);
            int32_t px = 120 + (int32_t)(fm_cosf(an) * rx), py = WL + (int32_t)(fm_sinf(an) * ry);
            if ((r + i) & 1)
                cv_rect(px & ~1, py, 3, 2, c);
        }
    }
    for (i = 0; i < 5; i++) {                    /* HYDRA: a letter at a time, out of the water; its reflection under */
        const int32_t SC = 7, W = 4 * SC, X0 = 120 - (5 * W - SC) / 2;
        float a = ease((ft - 900.0f - (float)i * 130.0f) / 650.0f);
        int32_t top = WL - 8 - 5 * SC, ly = WL + (int32_t)((float)(top - WL) * a), g, k;
        char ch[2] = {TITLE[i], 0};
        if (a <= 0.0f)
            continue;
        for (g = 0; PXF_CH[g] && PXF_CH[g] != ch[0]; g++)
            ;
        for (r = 0; r < 5; r++)
            for (k = 0; k < 3; k++) {
                int32_t cx = X0 + i * W + k * SC, cy = ly + r * SC, wob, gl;
                if (!(PXF[g] >> (14 - r * 3 - k) & 1u))
                    continue;
                gl = t > 2000u && t < 2600u && (cx - (int32_t)((t - 2000u) * 260u / 600u) + 20) / 16 == 0;   /* the glint */
                if (cy + SC <= WL)
                    cv_rect(cx, cy, SC, SC, gl ? C_WHITE : CY);
                else if (cy < WL)
                    cv_rect(cx, cy, SC, WL - cy, CY);
                wob = (int32_t)(fm_sinf(ft * 0.006f + (float)r * 1.7f) * 3.0f);   /* the reflection: upside down, wavering */
                if (a > 0.5f)
                    for (y = 0; y < SC; y += 2)
                        cv_rect(cx + wob, 2 * WL - cy - y, SC, 1, MID);
            }
    }
    if (t > 1900u) {                             /* by KOOBCeW, typed in */
        uint32_t n = (t - 1900u) / 70u;
        char b[11];
        for (i = 0; i < 10 && (uint32_t)i < n; i++)
            b[i] = BY[i];
        b[i] = 0;
        px_text(120 - px_w(BY, 3) / 2, 200, b, 3, n > 12u ? C_GRAY : C_WHITE);
    }
    if (t > 3600u) {                             /* away, through the dither, to black */
        int lvl = (int)((ft - 3600.0f) / 450.0f * 17.0f);
        for (y = y0; y < y0 + 120; y += 2)
            for (x = 0; x < 240; x += 2)
                if (BAYER[((y >> 1) & 3) * 4 + ((x >> 1) & 3)] < lvl)
                    cv_rect(x, y, 2, 2, C_BLACK);
    }
    cv_blit(0, (uint32_t)y0);
}

void app_splash(void) { lcd_fill(0, 0, 240, 240, C_BLACK); }   /* the boot's screen: the dark the intro starts from */

void app_ui_init(void)
{
    static uint8_t seen;
    touch_on(1);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.redraw = 1;
    if (!seen) {                                 /* the intro: at power-on only */
        seen = 1;
        ui.intro = 1;
        ui.intro_t0 = plat_ms();
        ui.touched = 0;
        isnd_skip = 0;
        isnd_go = 1;                             /* its sound, from this moment */
    }
}

void app_frame(void)
{
    static uint32_t n, last_mat = 0xFF, cpu_at;
    uint32_t now = plat_ms();
    input();
    speak();
    if (ui.intro) {
        uint32_t t = now - ui.intro_t0;
        if (!ui.touched && t < INTRO_MS) {
            intro_band(0, t);
            intro_band(120, t);
            return;
        }
        ui.intro = 0;
        if (ui.touched)
            isnd_skip = 1;                       /* (cut short: the sound goes too; else its tail rings on) */
        lcd_fill(0, 0, 240, 240, C_BLACK);
        ui.redraw = 1;
        ui.still = 0;
    }
    {                                    /* the steps: the bricks, the REC light, the pattern waiting */
        static int32_t last_step = -1;
        static uint8_t last_cur;
        if (sq.step != last_step || sq.cur != last_cur) {
            if (sq.rec || sq.cur != last_cur)
                ui.redraw = 1;
            last_step = sq.step;
            last_cur = sq.cur;
        }
    }
    if (ui.msg_until && now >= ui.msg_until) {
        ui.msg_until = 0;
        ui.redraw = 1;
    }
    if (now - cpu_at >= 1000u) {          /* the CPU figure, once a second */
        cpu_at = now;
        ui.redraw = 1;
    }
    if (ui.knob_lit >= 0 && now - ui.knob_at >= 900u) {
        ui.knob_lit = -1;
        ui.redraw = 1;
    }
    if (set.mat != last_mat) {
        last_mat = set.mat;
        ui.redraw = 1;
        ui.still = 0;
    }
    if (ui.redraw) {
        ui.redraw = 0;
        draw_head();
        draw_page();
    }
    if (++n & 1u)                        /* the tank at half the frame rate, and not at all while it is still */
        return;
    ui.frame++;
    if (still()) {
        if (ui.still)
            return;
        ui.still = 1;                    /* (drawn once more: the drop asleep) */
    } else {
        ui.still = 0;
    }
    draw_tank(ui.still);
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "voices"))
        *got = eng_voices();
    else if (!strcmp(what, "bubbles"))
        *got = eng_bubbles();
    else if (!strcmp(what, "impacts"))
        *got = eng_impacts();
    else if (!strcmp(what, "mat"))
        *got = set.mat;
    else if (!strcmp(what, "octave"))
        *got = set.octave;
    else if (!strcmp(what, "dirty"))
        *got = set_dirty;
    else if (!strcmp(what, "frozen"))
        *got = frozen;
    else if (!strcmp(what, "visc"))
        *got = set.v[P_VISC];
    else if (!strcmp(what, "page"))
        *got = set.page;
    else if (!strcmp(what, "attack"))
        *got = set.v[P_ATK];
    else if (!strcmp(what, "play"))
        *got = sq.play;
    else if (!strcmp(what, "rec"))
        *got = sq.rec;
    else if (!strcmp(what, "arp"))
        *got = sq.arp;
    else if (!strcmp(what, "pattern"))
        *got = sq.cur;
    else if (!strcmp(what, "notes"))
        *got = pat_notes(&pat[set.v[P_PAT]]);
    else if (!strcmp(what, "arp_steps"))
        *got = (int)arp_i;
    else if (!strcmp(what, "seq_notes"))
        *got = (int)seq_played;
    else if (!strcmp(what, "ext"))
        *got = sq.ext;
    else if (!strcmp(what, "bpm"))
        *got = (int)(sq.bpm + 0.5f);
    else if (!strcmp(what, "transpose")) {   /* SCALE on TRANSPOSE: 1 when every case is right */
        static const int8_t T[][5] = {   /* scale, note, root, steps, result */
            {0, 60, 60, 3, 63}, {1, 60, 60, 1, 62}, {1, 64, 60, 1, 65}, {1, 71, 60, 1, 72}, {1, 60, 60, -1, 59},
            {2, 63, 60, 2, 67}, {3, 69, 60, 1, 72}, {3, 61, 60, 1, 63}, {1, 60, 60, 7, 72}, {1, 60, 60, -8, 47},
        };
        int16_t sc = set.v[P_SCALE];
        uint32_t i;
        *got = 1;
        for (i = 0; i < sizeof T / sizeof T[0]; i++) {
            set.v[P_SCALE] = T[i][0];
            if (transpose(T[i][1], T[i][2], T[i][3]) != T[i][4]) {
                printf("  transpose scale %d %d from %d by %d: %d, not %d\n", T[i][0], T[i][1], T[i][2], T[i][3],
                       transpose(T[i][1], T[i][2], T[i][3]), T[i][4]);
                *got = 0;
            }
        }
        set.v[P_SCALE] = sc;
    }
    else
        return 0;
    return 1;
}
#endif
