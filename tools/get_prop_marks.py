"""Copy the player's prop marks from the console and print them.

python tools/get_prop_marks.py [host] [console folder]

In a level, Back + White + right trigger writes down the prop under the
crosshair (src/diagnostic/scene_prop_mark.inc) in prop-marks.txt beside the
game. This only reads that file; the copy goes to artifacts/prop-marks.txt."""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import xbox_hw  # noqa: E402

host = sys.argv[1] if len(sys.argv) > 1 else '10.0.0.231'
folder = sys.argv[2] if len(sys.argv) > 2 else 'F:\\OpenRedFaction'
x = xbox_hw.connect(host, 10)
try:
    data = x.getfile(folder.rstrip('\\') + '\\prop-marks.txt')
finally:
    x.close()
if data is None:
    sys.exit('No marks on the console yet.')
out = Path(__file__).resolve().parents[1] / 'artifacts/prop-marks.txt'
out.parent.mkdir(exist_ok=True)
out.write_bytes(data)
print(data.decode('latin1'))
