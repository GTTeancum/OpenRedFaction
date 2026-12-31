"""A static model's part is drawn at its own offset: RF.exe 516ec0 (flag 40 leaves it out)."""
import hashlib, math, random, struct, subprocess, sys
from pathlib import Path
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/'local/python'))
import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_EIP, UC_X86_REG_FPCW
exe = root/'Installed_Game/RF.exe'
assert hashlib.sha256(exe.read_bytes()).hexdigest() == 'b8fb9ab4c9bfc6f2868c30839d6cfc69f84b8c25d7e54eee1325f5b633c9b836'
image = pefile.PE(str(exe)).get_memory_mapped_image()
u = Uc(UC_ARCH_X86, UC_MODE_32); u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(data, 0x20000); u.mem_map(stop, 4096)
stack, part, shared, pose, flags = data+0x1f000, data+0x1000, data+0x2000, data+0x3000, data+0x4000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *v)
drawn = []
def hook(m, address, size, context):                 # 52fa40(shared, position, basis, ...)
    esp = m.reg_read(UC_X86_REG_ESP); back, model, at = struct.unpack('<3I', m.mem_read(esp, 12))
    drawn.append((model, struct.unpack('<3f', m.mem_read(at, 12))))
    m.reg_write(UC_X86_REG_ESP, esp+4); m.reg_write(UC_X86_REG_EIP, back)
u.hook_add(UC_HOOK_CODE, hook, begin=0x52fa40, end=0x52fa40)
rng = random.Random(0x516ec0); commands, expected = [], []
def unit(v): n = math.sqrt(sum(x*x for x in v)); return [x/n for x in v]
def cross(a, b): return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]
for case in range(4000):
    z = unit([rng.gauss(0, 1) for _ in range(3)]); x = unit(cross(unit([rng.gauss(0, 1) for _ in range(3)]), z)); basis = x+cross(z, x)+z
    position, offset, vertex = ([rng.uniform(-s, s) for _ in range(3)] for s in (90, 4, 3))
    normal = unit([rng.gauss(0, 1) for _ in range(3)]); plane = normal+[-sum(a*b for a, b in zip(normal, vertex))]
    bare = case % 4 == 0; drawn.clear()
    u.mem_write(part+0x8c, w(shared)); u.mem_write(shared+0x1c, f(*offset)); u.mem_write(pose, f(*position, *basis)); u.mem_write(flags, w(0x40 if bare else 0))
    u.mem_write(stack, w(stop, 0, part, pose, pose+12, flags, 0, 0)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(0x516ec0, stop, count=2000); assert len(drawn) == 1 and drawn[0][0] == shared
    origin = drawn[0][1]; world = lambda v, o, basis=basis: [o[k]+sum(v[r]*basis[r*3+k] for r in range(3)) for k in range(3)]
    expected.append((position, world(vertex, origin), world))
    commands.append(f(*([0]*3 if bare else offset), *vertex, *plane))
out = subprocess.check_output([str(root/'build/pc/Release/rf_static_part_place_probe.exe')], input=b''.join(commands)); worst = 0
assert len(out) == 28*len(expected)
for n, (position, want, world) in enumerate(expected):
    v = struct.unpack('<7f', out[n*28:n*28+28]); got = world(v[:3], position)
    error = max(abs(a-b) for a, b in zip(got, want)); worst = max(worst, error); assert error < 3e-5, (n, got, want)
    assert abs(sum(a*b for a, b in zip(v[:3], v[3:6]))+v[6]) < 3e-6, ('plane', n)
print(dict(result='PASS', cases=len(expected), worst=worst))
