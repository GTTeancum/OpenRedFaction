"""Compare thrown pieces with RF.exe 42a1d0, 419df0, 429d40 and 4133c0, up to
their request to 412e70, and the scattered contact of 49d330 (body flag 100)."""
import hashlib, math, random, struct, subprocess, sys
from pathlib import Path
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/'local/python'))
import pefile
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_EIP, UC_X86_REG_EAX, UC_X86_REG_FPCW
exe = root/'Installed_Game/RF.exe'
assert hashlib.sha256(exe.read_bytes()).hexdigest() == 'b8fb9ab4c9bfc6f2868c30839d6cfc69f84b8c25d7e54eee1325f5b633c9b836'
image = pefile.PE(str(exe)).get_memory_mapped_image()
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(data, 0x100000); u.mem_map(stop, 4096)
stack, entity, cls, projectile, thread = data+0xf0000, data+0x1000, data+0x4000, data+0x6000, data+0x7000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
r32 = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
def ret(value=None, pop=0):
    esp = u.reg_read(UC_X86_REG_ESP); back = r32(esp)
    if value is not None: u.reg_write(UC_X86_REG_EAX, value & 0xffffffff)
    u.reg_write(UC_X86_REG_ESP, esp+4+pop); u.reg_write(UC_X86_REG_EIP, back)
case = {}; made = []
def hook(m, address, size, context):
    esp = m.reg_read(UC_X86_REG_ESP); arg = lambda i: r32(esp+4+4*i)
    if address == 0x577eef: ret(thread)                     # CRT thread data: seed at +14
    elif address in (0x42a8e0, 0x42ad20): ret(0)
    elif address == 0x4895d0: ret(case['player'])
    elif address == 0x5034f0: m.mem_write(arg(4), f(*case['basis'])); m.mem_write(arg(5), f(*case['port'])); ret(0)
    elif address == 0x418e60: m.mem_write(arg(3), f(*case['port'])); m.mem_write(arg(4)+0x18, f(*case['axis'])); ret(0)
    elif address == 0x5001d0: ret(0)
    elif address == 0x502880: ret(1)
    elif address == 0x502b10: ret(0)
    elif address == 0x5034a0: ret(1)
    elif address == 0x5032f0: m.mem_write(arg(2), f(*case['axis'])); m.mem_write(arg(3), f(case['radius'])); ret(0)
    elif address == 0x4688d0: ret(0 if case['rings'] else -1)
    elif address == 0x412e70:
        made.append((bytes(m.mem_read(arg(3), 0x64)), struct.unpack('<f', w(arg(2)))[0], struct.unpack('<f', w(arg(5)))[0])); ret(0)
for a in (0x577eef, 0x42a8e0, 0x42ad20, 0x4895d0, 0x5034f0, 0x418e60, 0x5001d0, 0x502880, 0x502b10, 0x5034a0, 0x5032f0, 0x4688d0, 0x412e70):
    u.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
def call(address, *args):
    u.mem_write(stack, w(stop)+b''.join(args)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(address, stop, count=400000); assert u.reg_read(UC_X86_REG_EIP) == stop, hex(address)
rng = random.Random(0x412e70)
def unit(v): n = math.sqrt(sum(x*x for x in v)); return [x/n for x in v]
def cross(a, b): return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]
def turn():
    z = unit([rng.gauss(0, 1) for _ in range(3)]); x = unit(cross(unit([rng.gauss(0, 1) for _ in range(3)]), z)); return x+cross(z, x)+z
u.mem_write(0x5cb054, w(0))
commands, expected = [], []
for n in range(6000):
    kind = n % 4; seed = rng.getrandbits(32); basis = [struct.unpack('<f', f(x))[0] for x in turn()]
    point = [rng.uniform(-200, 200) for _ in range(3)]; carrier = [rng.uniform(-9, 9) for _ in range(3)]
    axis = unit([rng.gauss(0, 1) for _ in range(3)]) if kind == 0 else [rng.uniform(-2, 2) for _ in range(3)]
    if kind == 2: axis = [x*rng.uniform(1, 60) for x in axis]
    speed, radius, life = rng.uniform(.5, 9), rng.uniform(.02, 3), rng.choice((4000, 10000))
    material = rng.randrange(10); flag = rng.getrandbits(2) if kind == 3 else rng.getrandbits(1)
    if kind == 3: speed = rng.uniform(1, 20)
    case.update(basis=basis, player=flag, port=point, axis=axis, radius=radius, rings=flag & 1); made.clear()
    u.mem_write(entity, bytes(0x1800)); u.mem_write(thread+0x14, w(seed))
    u.mem_write(entity+0x294, w(cls)); u.mem_write(entity+0x3c, f(*point)); u.mem_write(entity+0x48, f(*basis)); u.mem_write(entity+0x80, w(1))
    u.mem_write(entity+0x7e0, f(*basis)); u.mem_write(entity+0x144, f(*carrier)); u.mem_write(entity+0x1fc, w(material)); u.mem_write(entity+0x1410, w(1))
    u.mem_write(projectile+0x60, f(*axis)); u.mem_write(0x85cd08+0x4a8, f(*axis)); u.mem_write(0x85cd08+0x4b4, f(speed))
    if kind == 0: call(0x42a1d0, w(entity))
    elif kind == 1: call(0x419df0, w(entity, 0x85cd08))
    elif kind == 2: call(0x429d40, w(entity, projectile))
    else: call(0x4133c0, w(entity, cls), w(0 if flag >> 1 else -1), w(life), f(speed), w(0))
    assert len(made) == 1, n
    desc, mass, size = made[0]
    expected.append(desc[:0x48]+f(mass, size)+desc[0x48:0x50]+desc[0x54:0x58]+u.mem_read(thread+0x14, 4))
    commands.append(w(kind, seed, flag, material)+f(*point, *basis, *axis, *carrier, *((radius, speed, life) if kind == 3 else (speed, 0, 0))))
actual = subprocess.check_output([str(root/'build/pc/Release/rf_pieces_probe.exe')], input=b''.join(commands))
worst = 0.0; row = 0x48+8+12+4; names = ('casing', 'clip', 'helmet', 'wreck')
assert len(actual) == row*len(expected)
for n, want in enumerate(expected):
    got = actual[n*row:(n+1)*row]
    a, b = struct.unpack('<20fiIII', got), struct.unpack('<20fiIII', bytes(want))
    for k in range(20):
        error = abs(a[k]-b[k]); worst = max(worst, error/max(1, abs(b[k]))); assert error <= 2e-5*max(1, abs(b[k])), (names[n % 4], n, k, a[k], b[k])
    assert a[20:22] == b[20:22] and a[22] == b[22] & 0xf and a[23] == b[23], (names[n % 4], n, a[20:], b[20:])
# Scattered contacts: 49d330 for a body with flag 100; material getters supplied.
stub = data+0x8000
u.mem_write(stub, b'\xd9\x05'+w(stub+32)+b'\xc3'); u.mem_write(stub+16, b'\xd9\x05'+w(stub+36)+b'\xc3')
u.hook_add(UC_HOOK_CODE, lambda m, a, s, c: m.reg_write(UC_X86_REG_EIP, stub), begin=0x4687e0, end=0x4687e0)
u.hook_add(UC_HOOK_CODE, lambda m, a, s, c: m.reg_write(UC_X86_REG_EIP, stub+16), begin=0x468810, end=0x468810)
commands, expected = [], []
for n in range(2000):
    seed = rng.getrandbits(32); normal = unit([rng.gauss(0, 1) for _ in range(3)]) if n % 3 else [0, 1, 0]
    pos = [rng.uniform(-10, 10) for _ in range(3)]
    v = [rng.uniform(.1, 3), rng.uniform(.05, .8), rng.uniform(0, .6), rng.uniform(.1, 1), rng.uniform(0, 2)]+pos
    v += [rng.uniform(-8, 8) for _ in range(3)]+[rng.uniform(-9, 9) for _ in range(6)]+[2, .2, .1, .2, 1, .3, .1, .3, .5]
    v += [pos[i]-.2*normal[i]+rng.uniform(-.05, .05) for i in range(3)]+normal+[0, -9.8, 0]
    raw = f(*v); v = struct.unpack('<35f', raw); body = entity
    u.mem_write(body, bytes(0x1500)); u.mem_write(thread+0x14, w(seed))
    for at, items in ((0x98, v[:1]), (0x88, v[1:2]), (0x90, v[2:3]), (0xe4, v[5:8]), (0x144, v[8:11]), (0x150, v[11:14]), (0x15c, v[14:17]), (0xc0, v[17:26]), (0x1b4, v[26:29]), (0x1c0, v[29:32])):
        u.mem_write(body+at, f(*items))
    u.mem_write(body+0x1a8, w(0x80000111, 0x1000)); u.mem_write(stub+32, f(*v[3:5])); u.mem_write(0x7c7058, f(*v[32:35]))
    call(0x49d330, w(body))
    expected.append(bytes(u.mem_read(body+0x88, 4)+u.mem_read(body+0x144, 24)+u.mem_read(body+0x15c, 12)+u.mem_read(body+0x1a8, 4)+u.mem_read(thread+0x14, 4)))
    commands.append(w(4, seed, 0, 0)+raw)
actual = subprocess.check_output([str(root/'build/pc/Release/rf_pieces_probe.exe')], input=b''.join(commands))
for n, want in enumerate(expected):
    got = actual[n*48:(n+1)*48]
    assert got == want, ('contact', n, struct.unpack('<10f2I', got), struct.unpack('<10f2I', want))
print(dict(result='PASS', contacts=len(expected), cases=6000, worst=worst, scope='casings, clips, helmets and wreckage up to the creation request'))
