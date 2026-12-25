"""Copy the packaged Xbox disc folder to a debug console's hard drive over xbdm.

usage: python tools/deploy_xbox_folder.py <host> [local folder] [remote folder]
       defaults: build/xbox/tester-disc  ->  F:\\OpenRedFaction

Touches only the one top-level folder it is given (created if missing).
Unchanged files (same size and SHA-256 as last time) are skipped; files that
are no longer in the local package are deleted from that folder only.
"""
import hashlib
import json
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import xbox_hw  # noqa: E402

BS = '\\'
ROOT = Path(__file__).resolve().parents[1]


def mirror(x, local, remote, manifest, prefix=''):
    sent = 0
    listing = x.dirlist(remote)
    if listing is None:
        x.ok('mkdir name="%s"' % remote.rstrip(BS))
        listing = {}
    entries = {p.name: p for p in local.iterdir()}
    for name, (size, is_dir) in listing.items():
        if name not in entries and name.lower() != 'prop-marks.txt':  # the player's marks
            if is_dir:
                raise RuntimeError('Refusing to remove unexpected console folder ' + remote + name)
            x.ok('delete name="%s"' % (remote + name))
            manifest.pop(prefix + name, None)
    for name, path in sorted(entries.items()):
        key = prefix + name
        if path.is_dir():
            sent += mirror(x, path, remote + name + BS, manifest, key + '/')
            continue
        size = path.stat().st_size
        stamp = [size, path.stat().st_mtime_ns]
        known = manifest.get(key)
        if name in listing and listing[name][0] == size and known and known[:2] == stamp:
            continue
        payload = path.read_bytes()
        digest = hashlib.sha256(payload).hexdigest()
        if name in listing and listing[name][0] == size and known and known[2] == digest:
            manifest[key] = stamp + [digest]
            continue
        print('send %-28s %10d' % (key, size), flush=True)
        x.sendfile(remote + name, payload)
        manifest[key] = stamp + [digest]
        sent += size
    final = x.dirlist(remote) or {}
    for name, path in entries.items():
        if path.is_file() and final.get(name, (None,))[0] != path.stat().st_size:
            raise RuntimeError('Console copy size mismatch: ' + prefix + name)
    return sent


def main():
    host = sys.argv[1]
    local = Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / 'build/xbox/tester-disc'
    remote = sys.argv[3] if len(sys.argv) > 3 else 'F:' + BS + 'OpenRedFaction' + BS
    if not remote.endswith(BS):
        remote += BS
    if remote[:3].upper() not in ('E:' + BS, 'F:' + BS, 'G:' + BS) or remote.rstrip(BS).count(BS) != 1:
        raise SystemExit('Remote must be one top-level folder on E:, F: or G:')
    manifest_path = ROOT / 'build/xbox' / ('deploy-%s.json' % remote[0].lower())
    try:
        manifest = json.loads(manifest_path.read_text())
    except (OSError, ValueError):
        manifest = {}
    x = xbox_hw.connect(host, timeout=600)
    try:
        sent = mirror(x, local, remote, manifest)
    finally:
        x.close()
        manifest_path.write_text(json.dumps(manifest))
    print('sent %.1f MiB to %s' % (sent / 1048576, remote))


if __name__ == '__main__':
    main()
