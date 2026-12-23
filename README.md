# HYDRA

Liquid sounds for the M-VAVE FM-1, to layer on drums and synths. Built on fm1-base (MPL-2.0).

## The idea: a library of liquids, played as gestures, in tune

A key starts a **gesture**: a physical process that throws micro-events (drops, bubbles, impacts, pops) into one
shared body of liquid. Nothing moves by an LFO. Everything moves because something happened:

- **Timing from physics.** A dripping faucet (a logistic map: more chaotic the faster it flows). A self-exciting cloud (crackle and bursts, a Hawkes process). A reservoir that fills and gulps. Waves that come in sets at irregular times, crash and drag back. Rain.
- **Sizes from a power law**, as in nature: many tiny events, a few big ones. Big ones are lower, louder and longer.
- **Every event pushes the pool** (a wave field) and the container. The pool shapes the **wash**: noise bands whose levels, centres and stereo places are the surface's waves.

**In tune.** Each key is its note. Each voice has a **body** (a glass, a metal basin, a bottle, a pipe, a tin roof,
a bucket, ice) whose modes sit on the note and ring when the events hit it. Some bodies are rubbed (a wet finger on a
glass rim, a kettle's whistle) or sweep to the note (a glass filling up). **TUNE** pulls the bubbles, the impacts and
the wash onto the note's harmonics: a stream that sings.

**ADSR on every voice**, sample by sample, on everything the voice makes: attack 0, short decay, sustain 0 is a
liquid drum hit; a long attack swells. **CHAOS 0** makes each key the same one-shot every time, noise included.

## The library: 52 scenes in 8 families

| Family | Scenes |
| --- | --- |
| DROPS | DRIP, CAVE, LEAK, SINK, MELT, HONEY, SPLASH |
| RAIN | DRIZZLE, RAIN, STORM, TIN ROOF, WINDOW, LEAVES, PUDDLE |
| FLOW | TRICKLE, BROOK, RIVER, RAPIDS, FALLS, FOUNTAIN, HOSE, DRAIN |
| SEA | LAPPING, SURF, BREAKER, PEBBLES, TIDE, WAKE |
| VESSEL | BASIN, BUCKET, GLASS, RIM, BOTTLE, GLUG, FILL, BATHTUB |
| FIZZ | FIZZ, SODA, CHAMPAGNE, BOIL, KETTLE, SIZZLE, STEAM |
| THICK | MUD, LAVA, SLIME, OOZE |
| DEEP | DEEP, SCUBA, REEF, ICE, CRACK |

## Controls

A button opens a page; K1..K4 move its four. The page's button is lit.

| Button | Page: K1, K2, K3, K4 |
| --- | --- |
| HOME | **MIX**: BUBBLE, DROP, NOISE, TONE (the scene's four layers: bubbles, impacts and pops, the wash, the body) |
| ENV | ATTACK, DECAY, SUSTAIN, RELEASE (times as shown: the decay and the release to -60 dB) |
| EDIT | **TONE**: TUNE, BODY (how long the body rings), VISC (thin and fast .. thick and slow), CHAOS |
| LFO | **MOTION**, no LFO: DRIFT (pitch and density wander), GUST (bursts that calm down), TIDE (an irregular swell), SYNC (the gusts on the beats, the tide on two bars) |
| FX | DRIVE, FILTER (middle off, left low-pass, right high-pass), DELAY (ping-pong on the tempo), VERB. FX again: **FX 2**, TIME (1/32 .. 1/2), FDBK, SIZE, RESO |
| GLO | BPM, SWING, CHAN (MIDI in; ALL), SCALE (CHROM, MAJOR, MINOR, PENTA: TUNE's harmonics and TRANSP's steps) |
| ARP | On and off at a touch. RATE (1/4 .. 1/32), MODE (UP, DOWN, RAND, CHORD), CHANCE, SCATTER |
| SEQ | PAT (1..8: while playing, the next comes in at the round's end), LENGTH (1..64), TRANSP (in the scale, from the pattern's lowest note), CHANCE |

| Control | Does |
| --- | --- |
| Keys | A gesture on that note: velocity = energy, pressure = keeps pouring (and holds the level) |
| PRESET | The scene, one by one |
| ALGO | A family on (its first scene) |
| SELECT (turned) | Shakes the container: the liquid swings and hits the walls, the wash surges and pans |
| SEL | Freeze: every gesture keeps flowing, released or not |
| PLAY | Plays and stops the pattern (and sends START, STOP) |
| REC | Records what you play, to the nearest 16th, round after round (from a stop it plays too). Held 2 s: the pattern cleared |
| OCT- / OCT+ | The octave |
| SAVE | Saves the settings and the eight patterns |

The mix, TUNE, BODY and VERB at 50 are the scene's own; 0 takes it away, 100 pushes it further than the scene goes.
All the knobs are global: a new scene keeps them.

**Demos.** Until the first SAVE, patterns 1..4 are demos, dark (D minor, its flat second now and then): 1 a slow
heavy groove (try HONEY, MUD, BUCKET), 2 a creeping melody (HONEY, GLASS, CAVE), 3 four low chords of two bars each
(DEEP, OOZE, LAVA, SURF), 4 drops at random, chance 60% (CAVE, REEF, ICE, with some DELAY). 5..8 are empty. REC held
2 s clears one.

**Clock.** The FM-1 keeps its own tempo and sends its clock over USB-MIDI. When a clock comes in (USB or TRS) it
follows it, with START and STOP; half a second without one, it is on its own again. The arp and the sequencer place
their notes to the sample. Only the keys go out as notes; the arp and the sequencer play the FM-1 only.

MIDI in over USB and TRS, on CHAN (or all): notes start gestures (in tune, into the arp and REC too), poly
aftertouch, channel pressure and CC1 pour, CC120/123 silence. Keys go out over USB-MIDI.

## Install

From [koobcew.com/hydra/install](https://koobcew.com/hydra/install/) in Chrome or Edge, with the FM-1 connected by USB.
The installer can also put M-VAVE's own firmware back. Or [play it in the browser](https://koobcew.com/hydra/emu/).

## Build

HYDRA builds with [fm1-base](https://github.com/charlesvestal/fm1-base) at commit
`3a1320992d02fc030cc195558d0dfad0368e1085`, cloned beside this repository (its README lists what it needs):

    git clone https://github.com/charlesvestal/fm1-base
    git -C fm1-base checkout 3a1320992d02fc030cc195558d0dfad0368e1085
    git -C fm1-base submodule update --init --recursive
    cd fm1-base
    python tools/build.py ../hydra --host       # simulator; then the tests:
    ../hydra/build/host/hydra_host ../hydra/tests/hydra.txt ../hydra/build/host
    # tests/play.txt: the clock, the arp, the sequencer; tests/screens.txt: the screens (build/host/s_*.png)
    python tools/build.py ../hydra --web        # browser emulator: build/emu
    python tools/build.py ../hydra              # device package (Docker running); --release X.Y for a release
    python tools/fm1_install.py --yes ../hydra/build/hydra.fwsc

On macOS with Homebrew, set `DYLD_FALLBACK_LIBRARY_PATH=/opt/homebrew/lib`.

## Licence

MPL-2.0 (`LICENSE`). Built on fm1-base by Charles Vestal and felucca-bsp, from Felucca by Leo Kuroshita, Hügelton
Instruments. M-VAVE and FM-1 are trademarks of their owners. HYDRA is not affiliated with M-VAVE.
