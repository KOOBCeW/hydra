#!/usr/bin/env python3
"""HYDRA's look on the site make_site.py writes: its own front page, and the emulator
   and install pages in the same colours.
   python3 site/skin.py OUT       (OUT: make_site's output folder; run it once, after make_site)"""
import pathlib, shutil, sys

HERE = pathlib.Path(__file__).parent
out = pathlib.Path(sys.argv[1])
shutil.copy(HERE / "index.html", out / "index.html")

STYLE = """<style>
/* HYDRA: the screen's night and water over fm1-base's page; one look, dark */
:root { --ground: #060612 !important; --ink: #d8e2f0 !important; --muted: #9aa6bc !important; --rule: #28283c !important;
        --accent: #80d0ff !important; --teal: #80d0ff !important; --card: #0c0c22 !important; --focus: #80d0ff !important;
        color-scheme: dark !important; }
body { padding-block: 20px 56px; }
body > header { align-items: center; gap: .6rem 1.4rem; margin-bottom: 1.2rem; }
body > header h1 a { display: block; line-height: 0; }
body > header h1 canvas { image-rendering: pixelated; image-rendering: crisp-edges; }
body > header nav { align-items: center; }
body > header nav a { font: 700 1rem/1 "Barlow Semi Condensed", sans-serif; text-decoration: none; }
body > header nav a.go { color: #060612; background: var(--accent); padding: .5rem .8rem .45rem; box-shadow: 4px 4px 0 #000; }
.start { background: rgba(6, 6, 18, .6); }
.start button { border-radius: 0; background: #80d0ff; color: #060612; box-shadow: 5px 5px 0 #000; letter-spacing: 0; font-weight: 700; }
.bar button, .speak button { border-radius: 0; border: 2px solid var(--rule); background: none; }
.bar button:hover, .speak button:hover { border-color: var(--accent); }
.bar button[aria-pressed="true"] { background: var(--accent); color: #060612; border-color: var(--accent); }
.speak { border-radius: 0; border: 2px dotted var(--rule); background: none; }
kbd { border-radius: 0; background: #0c0c22; border: 2px solid var(--rule); }
.try { display: grid; grid-template-columns: repeat(auto-fit, minmax(17rem, 1fr)); gap: 1rem 2.5rem; margin: 2.2rem 0 0; }
.try h2 { margin: 0 0 .6rem; line-height: 0; }
.try h2 canvas { image-rendering: pixelated; image-rendering: crisp-edges; }
.try ol, .try ul { margin: 0; padding-left: 1.3rem; }
.try li { margin-bottom: .3rem; }
.try li::marker { color: var(--accent); font-weight: 600; }
.try ul { list-style: none; padding: 0; }
</style>
"""

HEADER = """<header>
  <h1><a href="../" aria-label="HYDRA, back to its page"><canvas data-px="HYDRA" data-sc="6" aria-hidden="true"></canvas></a></h1>
  <p>Liquids for the M-VAVE FM-1, running here on the same code.</p>
  <nav><a href="../">About</a><a class="go" href="../install/">Install on your FM-1</a></nav>
</header>"""

TRY = """<div class="try">
  <section>
    <h2><canvas data-px="PLAY A DEMO" data-sc="3" aria-hidden="true"></canvas><span class="sr">Play a demo</span></h2>
    <ol>
      <li>Switch it on and wait for the drop to land.</li>
      <li>Press SEQ, then turn K1 to pick pattern 1 to 4.</li>
      <li>Press PLAY.</li>
      <li>Turn PRESET: HONEY, MUD, DEEP. Same notes, another liquid.</li>
      <li>Turn SELECT to shake the water; press it to freeze.</li>
    </ol>
  </section>
  <section>
    <h2><canvas data-px="ON THE KEYBOARD" data-sc="3" aria-hidden="true"></canvas><span class="sr">On the keyboard</span></h2>
    <ul>
      <li><kbd>Q</kbd> to <kbd>I</kbd> and <kbd>A</kbd> to <kbd>K</kbd>: the white keys</li>
      <li><kbd>1</kbd> to <kbd>0</kbd> and <kbd>-</kbd>: the black keys</li>
      <li><kbd>Z</kbd> <kbd>X</kbd>: octave down, up</li>
      <li><kbd>P</kbd> play, <kbd>O</kbd> record, <kbd>Esc</kbd> home</li>
      <li>Click the panel first; arrows turn a focused knob.</li>
    </ul>
  </section>
</div>
"""

PX = """<script>
/* the screen's 3x5 font (app.c PXF) for the titles */
(() => {
  const CH = 'ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.%-+/:!>bye', G = [0x2BED,0x6BAE,0x3923,0x6B6E,0x79A7,0x79A4,0x396B,
    0x5BED,0x7497,0x126A,0x5BAD,0x4927,0x5FED,0x6B6D,0x2B6A,0x6BA4,0x2B73,0x6BAD,0x388E,0x7492,0x5B6F,0x5B6A,0x5BFD,0x5AAD,
    0x5A92,0x72A7,0x7B6F,0x2C97,0x62A7,0x628E,0x5BC9,0x798E,0x39EF,0x7292,0x7BEF,0x7BCE,0x0002,0x52A5,0x01C0,0x05D0,
    0x12A4,0x0410,0x2482,0x4454,0x49AE,0x0B5E,0x07E3];
  const text = (c, s, x, y, sc, col) => { c.fillStyle = col; for (const ch of s) { const i = CH.indexOf(ch), g = i < 0 ? 0 : G[i];
    for (let b = 0; b < 15; b++) if (g >> (14 - b) & 1) c.fillRect(x + (b % 3) * sc, y + Math.floor(b / 3) * sc, sc, sc); x += 4 * sc; } };
  document.querySelectorAll('canvas[data-px]').forEach(cv => {
    const s = cv.dataset.px, sc = +cv.dataset.sc, d = Math.max(2, sc >> 1);
    cv.width = s.length * 4 * sc - sc + d; cv.height = 5 * sc + d;
    const c = cv.getContext('2d');
    text(c, s, d, d, sc, '#000');
    text(c, s, 0, 0, sc, sc > 4 ? '#80d0ff' : '#d8e2f0');
  });
})();
</script>
"""

INSTALL_STYLE = """<link rel="stylesheet" href="../fonts/fonts.css">
<style>
/* HYDRA: the same night and water; the steps and warnings stay fm1-base's */
:root { --bg: #060612 !important; --fg: #d8e2f0 !important; --dim: #9aa6bc !important; --accent: #80d0ff !important;
        --on-accent: #060612 !important; --focus: #80d0ff !important; color-scheme: dark; }
body { font-family: "Barlow", -apple-system, "Helvetica Neue", Arial, sans-serif; font-size: 17px; }
main { padding-top: 36px; }
h1 { margin: 8px 0 28px; line-height: 0; }
h1 canvas { image-rendering: pixelated; image-rendering: crisp-edges; max-width: 100%; }
h2 { font: 700 20px/1.2 "Barlow Semi Condensed", sans-serif; }
button { border-radius: 0; font-family: "Barlow Semi Condensed", sans-serif; font-weight: 700; box-shadow: 4px 4px 0 #000; }
button.plain, .lang { box-shadow: none; }
#go { font-size: 20px; padding: 10px 28px; }
.backup { border-radius: 0; border-style: dotted; }
#log, textarea { border-radius: 0; }
dialog { border-radius: 0; border: 2px solid #28283c; background: #0c0c22; }
progress { appearance: none; height: 10px; border: 0; background: #28283c; }
progress::-webkit-progress-bar { background: #28283c; }
progress::-webkit-progress-value { background: var(--accent); }
progress::-moz-progress-bar { background: var(--accent); }
</style>
"""

INSTALL_H1 = ('<h1><canvas data-px="INSTALL HYDRA" data-sc="5" aria-hidden="true"></canvas>'
              '<span class="sr">Install HYDRA</span></h1>')


def skin(rel, edits):
    f = out / rel
    page = f.read_text()
    for old, new in edits:
        assert page.count(old) == 1, f"skin.py: fm1-base's {rel} changed near {old!r}"
        page = page.replace(old, new)
    f.write_text(page)


skin("emu/index.html", [("</head>", STYLE + "</head>"),
                        ("<header>\n  <h1>HYDRA</h1>\n</header>", HEADER),
                        ("</details>\n", "</details>\n" + TRY),
                        ("</body>", PX + "</body>")])
skin("install/index.html", [("</head>", INSTALL_STYLE + "</head>"),
                            ("<h1>Install HYDRA</h1>", INSTALL_H1),
                            ("</body>", PX + "</body>")])
