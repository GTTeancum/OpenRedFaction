"""Package tools/installer/openrf_installer.py as one Windows program:
build/installer/OpenRedFactionInstaller.exe (PyInstaller).

Build the Xbox game first (tools/build-xbox.sh --tester): its default.xbe is
bundled. Then the two Windows helpers, with the C runtime built in:
  cmake -S . -B build/tools -A Win32 -DCMAKE_POLICY_DEFAULT_CMP0091=NEW
        -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
  cmake --build build/tools --config Release --target rf_dds_pack rf_ps2_tiles
The package holds only project code and the Orbitron font with its licence;
an allow-list below is the whole content, so no original game file can slip
in."""
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/installer'))
import openrf_installer as app  # noqa: E402



def main():
    out = ROOT / 'build/installer'
    stage = out / 'stage'
    shutil.rmtree(stage, ignore_errors=True)
    stage.mkdir(parents=True)
    contents = {n: app.bundled(n) for n in ('default.xbe', 'openrf.ini', 'rf_dds_pack.exe', 'rf_ps2_tiles.exe',
                                            'Orbitron.ttf', 'shapes.json')}
    contents['LICENSE-Orbitron-OFL.txt'] = ROOT / 'local/fonts/orbitron/OFL.txt'
    for name, source in contents.items():
        if not source.is_file():
            sys.exit('Missing %s: %s' % (name, source))
        shutil.copyfile(source, stage / name)
    command = [sys.executable, '-m', 'PyInstaller', '--noconfirm', '--onefile', '--log-level', 'WARN',
               '--name', 'OpenRedFactionInstaller', '--distpath', str(out), '--workpath', str(out / 'work'),
               '--specpath', str(out / 'work'), '--paths', str(ROOT / 'tools'), '--windowed']
    for name in contents:
        command += ['--add-data', '%s%s.' % (stage / name, os.pathsep)]
    for unused in ('av', 'scipy', 'pandas', 'matplotlib', 'IPython', 'PyQt5', 'PySide6', 'torch', 'cv2', 'pytest', 'setuptools'):
        command += ['--exclude-module', unused]
    subprocess.run(command + [str(ROOT / 'tools/installer/openrf_installer.py')], check=True)
    exe = out / 'OpenRedFactionInstaller.exe'
    print('%s (%.1f MB)' % (exe, exe.stat().st_size / 1e6))


if __name__ == '__main__':
    main()
