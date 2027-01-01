"""Compare the hands of a clock with RF.exe 4111a0, up to its requests to 517110."""
import hashlib, math, random, struct, subprocess, sys
from pathlib import Path
import pefile
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/'local/python'))
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_EIP, UC_X86_REG_EAX, UC_X86_REG_FPCW
exe = root/'Installed_Game/RF.exe'
assert hashlib.sha256(exe.read_bytes()).hexdigest() == 'b8fb9ab4c9bfc6f2868c30839d6cfc69f84b8c25d7e54eee1325f5b633c9b836'
image = pefile.PE(str(exe)).get_memory_mapped_image()
probe = str(root/'build/pc/Release/rf_clock_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(0, 0x1000); u.mem_map(data, 0x200000); u.mem_map(stop, 4096); stack = data+0x1f0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
rd = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
rf = lambda a, n: struct.unpack('<%df' % n, u.mem_read(a, 4*n))
made, clock = [], data+0x1000
def hook(m, address, size, context):
    esp = m.reg_read(UC_X86_REG_ESP); picture, n, points, uv, mode, color = struct.unpack('<6I', m.mem_read(esp+4, 24))
    assert n == 4 and rd(color) == 0xffffffff and mode & 0xffffff == 0x118c42
    made.append((picture, rf(points, 12)+rf(uv, 8))); m.reg_write(UC_X86_REG_ESP, esp+4); m.reg_write(UC_X86_REG_EIP, rd(esp))
u.hook_add(UC_HOOK_CODE, hook, begin=0x517110, end=0x517110)
rng = random.Random(0x4111a0); f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]
def norm(v): n = math.sqrt(sum(x*x for x in v)); return [x/n for x in v]
def cross(a, b): return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]
u.mem_write(0x5afb7c, w(1)); u.mem_write(0x5c97f4, w(2)); u.mem_write(0x5afb80, w(3)); cases, expect = [], []
for case in range(2000):
    forward = norm([rng.gauss(0, 1) for _ in range(3)]); right = norm(cross([rng.gauss(0, 1) for _ in range(3)], forward))
    basis = [f32(x) for x in right+cross(forward, right)+forward]; at = [f32(rng.uniform(-60, 60)) for _ in range(3)]
    radius = f32(rng.uniform(.1, 2)); t = f32(rng.choice([rng.uniform(0, 100), rng.uniform(0, 5000), rng.uniform(0, 300000)]))
    u.mem_write(clock+0x3c, f(*at, *basis)); u.mem_write(clock+0x78, f(radius)); u.mem_write(0x6460f4, f(t)); made.clear()
    u.mem_write(stack, w(stop, clock)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(0x4111a0, stop, count=400000); assert u.reg_read(UC_X86_REG_EIP) == stop and [m[0] for m in made] == [1, 2, 3]
    cases.append(f(*at, *basis, radius, t)); expect.append([m[1] for m in made])
out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout; worst = 0
for n, hands in enumerate(expect):
    for hand, want in enumerate(hands):
        for x, y in zip(struct.unpack_from('<20f', out, n*240+hand*80), want): worst = max(worst, abs(x-y)); assert abs(x-y) <= 3e-5, (n, hand, x, y)
print('clock PASS: 2000 clocks, 6000 hands, worst %.2g' % worst)
