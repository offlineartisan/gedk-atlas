"""Check each real Atlas window in the isolated test server and log stereo peaks."""

import hashlib
import math
import os
import re
import struct
import subprocess
import sys
import time
import wave
from pathlib import Path

from Xlib import X, display, error

D = Path(os.environ["ATLAS_DIR"])
if str(D) != os.environ["HOME"] or os.environ["DISPLAY"].find(":") != 0:
    raise SystemExit("Isolated test display and private home required")
with wave.open(str(D / "input.wav"), "wb") as f:
    f.setparams((2, 2, 48000, 0, "NONE", "not compressed"))
    f.writeframes(
        b"".join(
            struct.pack(
                "<hh", int(6553 * math.sin(i * 0.0576)), int(4800 * math.cos(i * 0.072))
            )
            for i in range(57600)
        )
    )
d = display.Display()
root = d.screen().root
conf = D / "config/REAPER/reaper.ini"
conf.write_text(
    "[REAPER]\nlinux_audio_mode=2\naudiomode=4\nvstpath64="
    + str(D / ".vst3")
    + "\nlastproject=\n"
)
cmd = [
    sys.argv[1],
    "-newinst",
    "-nosplash",
    "-new",
    "-ignoreerrors",
    "-cfgfile",
    str(conf),
    "-splashlog",
    str(D / "splash.log"),
    str(Path(__file__).resolve().with_name("reaper.lua")),
]
proc = subprocess.Popen(cmd, stdout=(D / "console").open("w"), stderr=subprocess.STDOUT)
deadline = time.monotonic() + 600
painted = set()
first = int(os.getenv("ATLAS_START", "1"))
last = int(os.getenv("ATLAS_END", "150"))
try:
    while time.monotonic() < deadline:
        if proc.poll() is not None:
            raise RuntimeError("host terminated")
        time.sleep(0.028)
        if not (D / "report.log").exists():
            continue
        report = (D / "report.log").read_text()
        if "\nFAIL\t" in report:
            raise RuntimeError(report[-440:])
        if "\nDONE\t" in report:
            rows = [
                r.split("\t") for r in report.splitlines() if r.startswith("PASS\t")
            ]
            assert len(rows) == len(painted) == last - first + 1
            assert (
                len([r for r in report.splitlines() if r.startswith("SCAN\t")]) == 150
            )
            silent = [
                r[1]
                for r in rows
                if not all(math.isfinite(v) and v > 1e-9 for v in map(float, r[-2:]))
            ]
            if silent:
                raise RuntimeError(f"No finite stereo signal from {silent}")
            print(
                "PASS",
                len(rows),
                "REAPER instances, parameter restores, painted editors and stereo playbacks, 150 scanned",
                flush=True,
            )
            break
        for w in root.query_tree().children:
            try:
                name = w.get_wm_name() or ""
                match = re.match(r"^VST3i?: Atlas (\d{3}) ", name)
                if not match:
                    continue
                ident = int(match.group(1))
                if ident in painted:
                    continue
                for container in w.query_tree().children:
                    for child in container.query_tree().children:
                        if child.get_attributes().map_state != X.IsViewable:
                            continue
                        size = child.get_geometry()
                        if (size.width, size.height) != (752, 346):
                            continue
                        data = child.get_image(
                            0, 0, 752, 346, X.ZPixmap, 0xFFFFFFFF
                        ).data

                        # Verify varied pixels in editor and controls, not just the DAW border.
                        def colors(y0, y1, data=data):
                            return len(
                                {
                                    data[j : j + 4]
                                    for j in range(y0 * 752 * 4, y1 * 752 * 4, 508)
                                }
                            )

                        if colors(39, 198) < 15 or colors(211, 341) < 15:
                            continue
                        painted.add(ident)
                        (D / f"{ident}.painted").write_text(
                            hashlib.sha256(data).hexdigest() + "\n"
                        )
                        if ident % 25 == 0:
                            print(f"Painted {ident:03}", flush=True)
            except error.XError:
                pass
    else:
        raise RuntimeError("timeout")
finally:
    if proc.poll() is None:
        proc.terminate()
        try:
            proc.wait(timeout=0.7)
        except subprocess.TimeoutExpired:
            proc.kill()
            proc.wait()
