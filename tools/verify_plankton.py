"""Compare the specks in water with RF.exe 497ff0 and 4980f0, up to their drawing requests."""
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
probe = str(root/'build/pc/Release/rf_plankton_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(0, 0x1000); u.mem_map(data, 0x200000); u.mem_map(stop, 4096); stack = data+0x1f0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
rd = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
rf = lambda a, n: struct.unpack('<%df' % n, u.mem_read(a, 4*n))
player, room, force = (data+0x1000*i for i in range(1, 4)); state = {}
def back(m, eax=0, pop=0): esp = m.reg_read(UC_X86_REG_ESP); m.reg_write(UC_X86_REG_EAX, eax & 0xffffffff); m.reg_write(UC_X86_REG_EIP, rd(esp)); m.reg_write(UC_X86_REG_ESP, esp+4+pop)
def arg(m, i): return rd(m.reg_read(UC_X86_REG_ESP)+4+4*i)
def put(values):
    def g(m): m.mem_write(arg(m, 0), f(*state[values])); back(m, arg(m, 0))
    return g
def rand(m): state['seed'] = (state['seed']*0x343fd+0x269ec3) & 0xffffffff; back(m, state['seed'] >> 16 & 0x7fff)
def timer(m): state['ms'] = arg(m, 0); back(m, 0, 4)
def draw(m): state['drawn'].append((arg(m, 0)-0x7bd9e8)//32); back(m)
hooks = {0x40d760: put('eye'), 0x40d780: put('basis'), 0x40e0a0: lambda m: back(m, room), 0x436320: back, 0x57312d: rand, 0x45cd20: lambda m: back(m, force if state['wet'] else 0),
    0x50d000: back, 0x50d060: back, 0x515b40: draw, 0x4fa3f0: lambda m: back(m, state['turn']), 0x4fa360: timer, 0x5735cd: back, 0x50f6a0: back}
for at in hooks: u.hook_add(UC_HOOK_CODE, lambda m, a, s, c: hooks[a](m), begin=at, end=at)
rng = random.Random(0x4980f0); cases, expect = [], []; shown = back_in = 0
u.mem_write(0x7bd9b4, f(6.6000003815)); u.mem_write(0x7bd9dc, f(36)); u.mem_write(0x7c763c, w(player)); u.mem_write(player+0xc4, w(player)); u.mem_write(0x5a00b0, w(16))
def call(at): u.mem_write(stack, w(stop)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f); u.emu_start(at, stop, count=2000000); assert u.reg_read(UC_X86_REG_EIP) == stop
def unit():
    while 1:
        v = [rng.gauss(0, 1) for _ in range(3)]; n = math.sqrt(sum(x*x for x in v))
        if n > .1: return [x/n for x in v]
for case in range(1500):
    seed = rng.getrandbits(32); start = case < 20; state.update(seed=seed, turn=int(rng.random() < .3), wet=int(rng.random() < .5), ms=0, drawn=[])
    eye = [rng.uniform(-200, 200) for _ in range(3)]; fwd = unit(); surface = eye[1]+rng.uniform(0, 8); seconds = rng.uniform(.005, .05); drift = [rng.uniform(-.5, .5) for _ in range(3)]
    state['eye'] = eye; state['basis'] = [0]*6+fwd; turn3 = [rng.uniform(-1, 1) for _ in range(6)]+unit(); flags = rng.choice([0, 4, 8, 4])|rng.choice([0, 0, rng.randrange(16) << 16]); strength = rng.uniform(-5, 20)
    region = w(1, 7, flags)+f(*[x+rng.uniform(-4, 4) for x in eye])+f(*turn3)+f(rng.uniform(370, 900))+f(*[-1e5]*3)+f(*[1e5]*3)+f(1e5, 1e5, 1e5)+f(strength)+w(1); assert len(region) == 27*4
    motes = b''.join(f(*[x+rng.uniform(-7, 7) for x in eye], *[rng.uniform(-1.5, 1.5) for _ in range(3)], rng.uniform(.02, .05))+bytes(rng.randrange(256) for _ in range(4)) for _ in range(16))
    u.mem_write(0x7bd9e8, motes); u.mem_write(0x7c59f0, f(*drift)); u.mem_write(0x5a4014, f(seconds)); u.mem_write(room+0xc, f(0)); u.mem_write(room+0x184, w(1)); u.mem_write(room+0x188, f(surface))
    u.mem_write(force, region[:0x3c]+region[0x3c:0x40]+region[0x40:]); u.mem_write(force+0x64, f(strength))
    call(0x497ff0 if start else 0x4980f0)
    expect.append((state['seed'], 0 if start else state['ms'], sum(1 << i for i in state['drawn']), rf(0x7c59f0, 3), bytes(u.mem_read(0x7bd9e8, 512)), start))
    cases.append(w(seed, start, state['turn'], state['wet'])+f(*eye, *fwd, surface, seconds, *drift)+region+motes)
out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout; size = 24+512; assert len(out) == size*len(cases)
worst = 0
for n, (seed, ms, drawn, drift, motes, start) in enumerate(expect):
    got = out[n*size:(n+1)*size]
    if start: motes = b''.join(motes[i*32:i*32+31]+b'\xff' for i in range(16)) # alpha is not set yet; 1,024 are made there, 16 here
    else: assert struct.unpack_from('<I', got)[0] == seed, n
    assert struct.unpack_from('<2I', got, 4) == (ms, drawn), (n, struct.unpack_from('<2I', got, 4), ms, drawn); shown += bin(drawn).count('1')
    for i in range(16):
        a, b = struct.unpack_from('<7f4B', got, 24+32*i), struct.unpack_from('<7f4B', motes, 32*i)
        assert a[7:10] == b[7:10] and (start or not drawn >> i & 1 or a[10] == b[10]), (n, i, a, b); worst = max([worst]+[abs(x-y)/max(1, abs(y)) for x, y in zip(a[:7], b[:7])])
assert worst < 1e-6, worst
print('plankton PASS: %d specks, %d shown, worst %.1e' % (16*len(cases), shown, worst))
