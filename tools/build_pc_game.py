"""Build the PC test version (the Xbox program on Direct3D 9) into PC_Build.

python tools/build_pc_game.py [--files]
--files also (re)creates the game files: hard links to Installed_Game, the
movies, and the menu and texture packs. An Xbox build must have run once: it
generates the vertex programs under src/platform/xbox. Close the game first.
"""
import os, shutil, subprocess, sys
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
OUT, WORK = ROOT/'PC_Build', ROOT/'build'/'pcgame'
def run(*a): subprocess.run([str(x) for x in a], cwd=ROOT, check=True)
def link(source, target):
    target.unlink(missing_ok=True)
    try: os.link(source, target)
    except OSError: shutil.copy2(source, target)
def main():
    if not (WORK/'CMakeCache.txt').exists():
        run('cmake', '-S', ROOT, '-B', WORK, '-A', 'Win32', '-DBUILD_TESTING=OFF',
            '-DCMAKE_POLICY_DEFAULT_CMP0091=NEW', '-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded')
    run('cmake', '--build', WORK, '--config', 'Release', '--target', 'rf_pc_game', '--', '-m', '-v:m')
    (OUT/'movies').mkdir(parents=True, exist_ok=True)
    if '--files' in sys.argv or not (OUT/'tables.vpp').exists():
        game = ROOT/'Installed_Game'
        for name in 'tables levels1 levels2 levels3 levelsm maps1 maps2 maps3 maps4 maps_en meshes motions audio music ui'.split():
            link(game/f'{name}.vpp', OUT/f'{name}.vpp')
        link(game/'bluebeard.bty', OUT/'bluebeard.bty')
        for p in (ROOT/'build'/'data').glob('*.bin'): link(p, OUT/p.name)
        for p in (ROOT/'build'/'data'/'movies').glob('*.pss'): link(p, OUT/'movies'/p.name)
        run('cmake', '--build', WORK, '--config', 'Release', '--target', 'rf_dds_pack', '--', '-v:m')
        run(WORK/'Release'/'rf_dds_pack.exe', game, OUT/'rfdds.vpp')
        run(sys.executable, ROOT/'tools'/'build_ps2_menu_pack.py', ROOT/'Red Faction (USA) (v2.00).iso', OUT/'ps2menu.vpp')
        (OUT/'tester-profile.flag').write_bytes(b'RFTEST1\n')
    if not (OUT/'openrf.ini').exists():
        text = (ROOT/'platforms'/'xbox'/'openrf.ini').read_text()
        (OUT/'openrf.ini').write_text(text.replace('frame_rate = 30\n', 'frame_rate = 60\n'))
    shutil.copy2(ROOT/'src'/'platform'/'pc'/'host'/'CONTROLS.txt', OUT/'CONTROLS.txt')
    shutil.copy2(WORK/'Release'/'OpenRedFaction.exe', OUT/'OpenRedFaction.exe')
    print('Ready:', OUT/'OpenRedFaction.exe')
main()
