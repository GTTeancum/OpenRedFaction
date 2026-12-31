"""Compare the damage direction arrows with RF.exe 4a5a20, 4a5af0, 43a1c0 and 50d570."""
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
probe = str(root/'build/pc/Release/rf_damage_direction_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(data, 0x100000); u.mem_map(stop, 4096)
stack, player, entity, vector = data+0xf0000, data+0x2000, data+0x8000, data+0x1000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]
arg = lambda n: struct.unpack('<I', u.mem_read(u.reg_read(UC_X86_REG_ESP)+4*n, 4))[0]
size = [0, 0]; corners = []
def hook(m, address, length, context):
    if address == 0x426fc0: m.reg_write(UC_X86_REG_EAX, entity)
    elif address == 0x510630: m.mem_write(arg(2), w(size[0])); m.mem_write(arg(3), w(size[1]))
    elif address == 0x50df80:
        table = arg(2); corners.clear()
        for k in range(4):
            v, = struct.unpack('<I', m.mem_read(table+4*k, 4)); corners.insert(0, struct.unpack('<2f', m.mem_read(v+0xc, 8)))
            uv = struct.unpack('<2f', m.mem_read(v+0x1c, 8)); assert uv == ((0, 0), (1, 0), (1, 1), (0, 1))[3-k]
    esp = m.reg_read(UC_X86_REG_ESP); back, = struct.unpack('<I', m.mem_read(esp, 4))
    m.reg_write(UC_X86_REG_ESP, esp+4); m.reg_write(UC_X86_REG_EIP, back)
for a in (0x426fc0, 0x50d060, 0x510630, 0x50df80): u.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
def call(address, *args):
    u.mem_write(stack, w(stop)+b''.join(args)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(address, stop, count=100000); assert u.reg_read(UC_X86_REG_EIP) == stop
    return u.reg_read(UC_X86_REG_EAX)
rng = random.Random(0x4a5a20)
def cross(a, b): return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]
def norm(v): n = math.sqrt(sum(x*x for x in v)); return [x/n for x in v]
cases, expected = [], []
for case in range(8192):
    forward = norm([rng.gauss(0, 1), rng.gauss(0, .3), rng.gauss(0, 1)]); right = norm(cross([0, 1, 0], forward)); up = cross(forward, right)
    basis = [f32(x) for x in right+up+forward]; travel = [f32(rng.gauss(0, 20)) for _ in range(3)]
    if case % 16 == 0: travel[0] = travel[2] = 0.0
    if case % 16 == 1: travel[case//16 % 2*2] = 0.0
    level = [f32(rng.random()) if rng.random() < .8 else 0.0 for _ in range(4)]; seconds = f32(rng.uniform(.001, .25))
    sides = rng.randrange(16); size[:] = [rng.choice((32, 64, 100, 128)), rng.choice((32, 64, 100, 128))]
    centre = [float(rng.randrange(0, 640)), float(rng.randrange(0, 480))]; radians = [0.0, f32(4.71239), f32(3.14159), f32(1.5708)][case % 4]
    u.mem_write(player, bytes(0x1300)); u.mem_write(player+0x14, w(7)); u.mem_write(entity+0x48, f(*basis)); u.mem_write(vector, f(*travel))
    side = call(0x4a5a20, w(player), w(vector))
    u.mem_write(player+0x11e0, f(*level)); u.mem_write(0x5a4014, f(seconds)); call(0x4a5af0, w(player), w(sides)); call(0x43a1c0, w(player))
    after = struct.unpack('<4f', u.mem_read(player+0x11e0, 16)); left = struct.unpack('<I', u.mem_read(player+0x10, 4))[0]
    call(0x50d570, w(5), f(*centre), f(1.0), f(radians), w(0))
    cases.append(f(*basis, *travel, *level, seconds, *centre, *size, radians)+w(sides)); expected.append((side, after, left, list(corners)))
out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout
assert len(out) == 56*len(cases); worst = 0.0; count = {}
for i, (side, after, left, points) in enumerate(expected):
    r = struct.unpack_from('<I4fI8f', out, 56*i); assert r[0] == side and r[1:5] == after and r[5] == left == 0, (i, r, side, after)
    count[side] = count.get(side, 0)+1
    for a, b in zip(r[6:], (x for p in points for x in p)): worst = max(worst, abs(a-b)); assert abs(a-b) < 1e-3, (i, r[6:], points)
print('PASS %d hits, sides %s, worst corner difference %.3g' % (len(cases), sorted(count.items()), worst))
