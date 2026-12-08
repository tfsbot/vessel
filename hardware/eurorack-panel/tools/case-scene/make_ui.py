#!/usr/bin/env python3
"""Makes the screen pictures for the case renders: the real Touch Panel page
(rackbridge/vcv-receiver/res/touch.html) fed a sample layout instead of a connection to Rack,
screenshotted with headless Chrome at each screen's size.
Usage: python3 make_ui.py [path/to/chrome]"""
import json, os, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TOUCH = os.path.join(HERE, "..", "..", "..", "..", "rackbridge", "vcv-receiver", "res", "touch.html")
CHROME = sys.argv[1] if len(sys.argv) > 1 else (shutil.which("chrome") or shutil.which("chromium")
                                                  or r"C:\Program Files\Google\Chrome\Application\chrome.exe")

C = {"amber": "#f5a524", "teal": "#20b2aa", "pink": "#e8467c", "blue": "#4f8cff", "green": "#3ccf6e", "violet": "#9b6bff"}

def build(spec, cols, rows):
    controls, values = [], []
    for i, s in enumerate(spec):
        t, x, y, w, h, label, color, v, text = s[:9]
        maps = [{"h": i * 2, "name": label}]
        values.append((i * 2, v, text))
        if t == "xy":
            maps.append({"h": i * 2 + 1, "name": label})
            values.append((i * 2 + 1, s[9], s[10]))
        controls.append(dict(type=t, x=x, y=y, w=w, h=h, page=0, label=label, color=C[color], maps=maps))
    return ({"t": "layout", "cols": cols, "rows": rows, "pages": ["Voice", "Effects", "Sequence"], "controls": controls},
            {"t": "values", "v": values})

LAND = [
    ("fader", 0, 0, 1, 4, "Cutoff", "amber", 0.72, "2.4 kHz"),
    ("fader", 1, 0, 1, 4, "Resonance", "amber", 0.38, "38 %"),
    ("fader", 2, 0, 1, 4, "Env amt", "pink", 0.55, "+5.5 V"),
    ("fader", 3, 0, 1, 4, "Decay", "pink", 0.26, "340 ms"),
    ("knob", 4, 0, 1, 2, "Detune", "teal", 0.62, "+12 ct"),
    ("knob", 5, 0, 1, 2, "Drive", "teal", 0.3, "30 %"),
    ("xy", 6, 0, 2, 2, "Morph", "violet", 0.66, "X 66 %", 0.4, "Y 40 %"),
    ("button", 4, 2, 1, 1, "Preset 1", "blue", 1, ""),
    ("button", 5, 2, 1, 1, "Preset 2", "blue", 0, ""),
    ("button", 6, 2, 1, 1, "Preset 3", "blue", 0, ""),
    ("button", 7, 2, 1, 1, "Preset 4", "blue", 0, ""),
    ("toggle", 4, 3, 2, 1, "Run", "green", 1, "Playing"),
    ("button", 6, 3, 2, 1, "Reset", "pink", 0, ""),
]
PORT = [
    ("fader", 0, 0, 1, 4, "Cutoff", "amber", 0.72, "2.4 kHz"),
    ("fader", 1, 0, 1, 4, "Resonance", "amber", 0.38, "38 %"),
    ("fader", 2, 0, 1, 4, "Env amt", "pink", 0.55, "+5.5 V"),
    ("fader", 3, 0, 1, 4, "Decay", "pink", 0.26, "340 ms"),
    ("xy", 0, 4, 2, 2, "Morph", "violet", 0.66, "X 66 %", 0.4, "Y 40 %"),
    ("knob", 2, 4, 1, 1, "Detune", "teal", 0.62, "+12 ct"),
    ("knob", 3, 4, 1, 1, "Drive", "teal", 0.3, "30 %"),
    ("toggle", 2, 5, 2, 1, "Run", "green", 1, "Playing"),
    ("button", 0, 6, 1, 1, "Preset 1", "blue", 1, ""),
    ("button", 1, 6, 1, 1, "Preset 2", "blue", 0, ""),
    ("button", 2, 6, 1, 1, "Preset 3", "blue", 0, ""),
    ("button", 3, 6, 1, 1, "Preset 4", "blue", 0, ""),
    ("button", 0, 7, 4, 1, "Reset", "pink", 0, ""),
]

src = open(TOUCH, encoding="utf-8").read()
tmp = tempfile.mkdtemp()
pages = {}
for name, spec, cols, rows in [("land", LAND, 8, 4), ("port", PORT, 4, 8)]:
    layout, values = build(spec, cols, rows)
    fake = """<script>
class WebSocket { constructor(){ this.readyState=1; setTimeout(()=>{ this.onopen&&this.onopen();
  this.onmessage({data: JSON.stringify(%s)}); this.onmessage({data: JSON.stringify(%s)});
  // a finger on the first fader
  setTimeout(()=>{ const f=document.querySelector('.ctl.fader'); if(f) f.classList.add('active'); }, 50); }, 10); }
  send(){} close(){} }
localStorage.setItem("rt_page","0");
</script>
""" % (json.dumps(layout), json.dumps(values))
    page = os.path.join(tmp, f"ui-{name}.html")
    open(page, "w", encoding="utf-8").write(src.replace('<script>\n"use strict";', fake + '<script>\n"use strict";', 1))
    pages[name] = page

os.makedirs(os.path.join(HERE, "ui"), exist_ok=True)
for page, w, h, out in [("land", 1280, 720, "td2-land.png"), ("port", 720, 1280, "td2-port.png"), ("land", 800, 480, "orig7.png")]:
    subprocess.run([CHROME, "--headless=new", "--disable-gpu", "--hide-scrollbars", "--force-device-scale-factor=1",
                    "--virtual-time-budget=2000", f"--window-size={w},{h}",
                    f"--screenshot={os.path.join(HERE, 'ui', out)}", "file:///" + pages[page].replace(os.sep, "/")],
                   check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    print("wrote", out)
