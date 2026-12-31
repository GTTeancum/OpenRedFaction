#!/usr/bin/env bash
set -euo pipefail
export NXDK_DIR="${NXDK_DIR:-/c/nxdk}"
export PATH="$NXDK_DIR/bin:/clang64/bin:/mingw64/bin:/usr/bin:$PATH"
root="$(cd "$(dirname "$0")/.." && pwd)"
# Explicit tester packaging is separate from every existing diagnostic recipe.
if [[ "${1:-}" == "--tester" ]]; then
    shift
    exec bash "$root/tools/build-xbox-tester.sh" "$@"
fi
mkdir -p "$root/build/xbox"
profile="${RF_GEOMOD_EXPANDED_PROFILE:-0}"
case "$profile" in 0|1) ;; *) echo "RF_GEOMOD_EXPANDED_PROFILE must be 0 or 1" >&2; exit 1 ;; esac
profile_stamp="$root/build/xbox/geomod-profile.stamp"
if [[ ! -f "$profile_stamp" ]] || [[ "$(cat "$profile_stamp")" != "$profile" ]]; then
    printf '%s\n' "$profile" > "$profile_stamp"
fi
export RF_GEOMOD_EXPANDED_PROFILE="$profile"

# The scene streams authored controller samples from the local original archive.
# Disc data remains ignored; the archive is never loaded wholesale into RAM.
mkdir -p "$root/build/xbox/disc"
if [[ "$root/Installed_Game/bluebeard.bty" -nt "$root/build/xbox/disc/bluebeard.bty" ]]; then
    cp "$root/Installed_Game/bluebeard.bty" "$root/build/xbox/disc/bluebeard.bty"
    rm -f "$root/build/xbox/redfaction-diagnostic.iso"
fi
# Recreate private asset copies after routine cleanup. Previously most archives
# required a manual first-time copy, so a cleaned tree built an unbootable disc.
# Newer staged fixture archives remain intact for bounded harnesses.
for archive in tables levels1 levels2 levels3 levelsm maps1 maps2 maps3 maps4 maps_en meshes motions audio music ui; do
    if [[ ! -f "$root/build/xbox/disc/$archive.vpp" || "$root/Installed_Game/$archive.vpp" -nt "$root/build/xbox/disc/$archive.vpp" ]]; then
        cp "$root/Installed_Game/$archive.vpp" "$root/build/xbox/disc/$archive.vpp"
        rm -f "$root/build/xbox/redfaction-diagnostic.iso"
    fi
done
# Prepared from the user's verified executable; no original geometry is tracked.
if [[ ! -f "$root/build/data/geomod-template.bin" ]]; then
    echo "Run python tools/inspect_geomod_template.py and python tools/pack_geomod_template.py first." >&2
    exit 1
fi
if [[ "$root/build/data/geomod-template.bin" -nt "$root/build/xbox/disc/geomod-template.bin" ]]; then
    cp "$root/build/data/geomod-template.bin" "$root/build/xbox/disc/geomod-template.bin"
    rm -f "$root/build/xbox/redfaction-diagnostic.iso"
fi
for shape in driller-single driller-double; do
    if [[ ! -f "$root/build/data/$shape.bin" ]]; then
        echo "Run python tools/pack_driller_templates.py first." >&2
        exit 1
    fi
    if [[ "$root/build/data/$shape.bin" -nt "$root/build/xbox/disc/$shape.bin" ]]; then
        cp "$root/build/data/$shape.bin" "$root/build/xbox/disc/$shape.bin"
        rm -f "$root/build/xbox/redfaction-diagnostic.iso"
    fi
done
# The hole an APC leaves in walls, from the same tool.
if [[ ! -f "$root/build/data/apc-ram.bin" ]]; then
    echo "apc-ram.bin is missing, so APCs will not break walls. Run python tools/pack_driller_templates.py again." >&2
elif [[ "$root/build/data/apc-ram.bin" -nt "$root/build/xbox/disc/apc-ram.bin" ]]; then
    cp "$root/build/data/apc-ram.bin" "$root/build/xbox/disc/apc-ram.bin"
    rm -f "$root/build/xbox/redfaction-diagnostic.iso"
fi
# Full-size DXT texture pack, generated from the user's own archives by the
# host tool (never tracked). Rebuild it when missing or older than maps1.vpp.
pack_tool="$root/build/pc/Release/rf_dds_pack.exe"
if [[ -x "$pack_tool" && ( ! -f "$root/build/data/rfdds.vpp" || "$root/Installed_Game/maps1.vpp" -nt "$root/build/data/rfdds.vpp" ) ]]; then
    "$pack_tool" "$root/Installed_Game" "$root/build/data/rfdds.vpp"
fi
if [[ -f "$root/build/data/rfdds.vpp" && "$root/build/data/rfdds.vpp" -nt "$root/build/xbox/disc/rfdds.vpp" ]]; then
    cp "$root/build/data/rfdds.vpp" "$root/build/xbox/disc/rfdds.vpp"
    rm -f "$root/build/xbox/redfaction-diagnostic.iso"
fi
# User-editable settings beside default.xbe (frame rate and fallback).
if [[ "$root/platforms/xbox/openrf.ini" -nt "$root/build/xbox/disc/openrf.ini" ]]; then
    cp "$root/platforms/xbox/openrf.ini" "$root/build/xbox/disc/openrf.ini"
    rm -f "$root/build/xbox/redfaction-diagnostic.iso"
fi
cd "$root/build/xbox"
# Repack changed disc flags without make -W default.xbe, which can suppress
# rebuilding that XBE even when compilation produces a newer main.exe.
if [[ "${1:-}" == "--repack" ]]; then
    shift
    rm -f "$root/build/xbox/redfaction-diagnostic.iso"
fi
exec make -f "$root/platforms/xbox/Makefile" -j4 "$@"
