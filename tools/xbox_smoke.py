"""Launch the deployed game on a debug console and check it keeps running.

usage: python tools/xbox_smoke.py <host> [xbe path] [seconds]
       defaults: F:\\OpenRedFaction\\default.xbe, 90 s

Reads a few counters by address from build/xbox/main.map (no input is sent):
the frontend menu/trace words and the frame-failure word. Reports whether the
title is still answering and whether its counters moved. Not a gameplay test.
"""
import re
import struct
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import xbox_hw  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
WATCH = ('rf_xbox_frontend_menu', 'rf_xbox_frontend_trace', 'rf_xbox_frame_failure',
         'rf_player_frame_clock', 'campaign_total_frames')


def symbols():
    text = (ROOT / 'build/xbox/main.map').read_text(errors='replace')
    out = {}
    for name in WATCH:
        m = re.search(r'\s_%s\s+([0-9a-f]{16})\s' % re.escape(name), text)
        if m:
            out[name] = int(m[1], 16)
    return out


def sample(host, syms):
    x = xbox_hw.connect(host, 20)
    try:
        return {n: struct.unpack('<4I', x.getmem(a, 16)) for n, a in syms.items()}
    finally:
        x.close()


def main():
    host = sys.argv[1]
    xbe = sys.argv[2] if len(sys.argv) > 2 else 'F:\\OpenRedFaction\\default.xbe'
    seconds = int(sys.argv[3]) if len(sys.argv) > 3 else 90
    syms = symbols()
    x = xbox_hw.launch(host, xbe)
    try:
        print('running:', x.cmd('xbeinfo running'))
    finally:
        x.close()
    start = time.monotonic()
    prev = None
    while time.monotonic() - start < seconds:
        time.sleep(10)
        try:
            now = sample(host, syms)
        except Exception as exc:  # noqa: BLE001
            print('%3ds  console not answering: %s' % (time.monotonic() - start, exc))
            continue
        moved = prev is not None and now != prev
        print('%3ds  %s%s' % (time.monotonic() - start,
              ' '.join('%s=%s' % (k.replace('rf_', ''), list(v[:2])) for k, v in now.items()),
              '  (changed)' if moved else ''))
        prev = now
    x = xbox_hw.connect(host, 20)
    try:
        print('still running:', x.cmd('xbeinfo running'))
    finally:
        x.close()


if __name__ == '__main__':
    main()
