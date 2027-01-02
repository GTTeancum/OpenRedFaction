"""Compare how the submarine and the fighters gain speed and coast with RF.exe 49f3c0 (modes 7 and 9)."""
import hashlib, math, random, struct, subprocess, sys
from pathlib import Path
import pefile
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/'local/python'))
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_EIP, UC_X86_REG_EAX, UC_X86_REG_ESI, UC_X86_REG_FPCW
exe = root/'Installed_Game/RF.exe'
assert hashlib.sha256(exe.read_bytes()).hexdigest() == 'b8fb9ab4c9bfc6f2868c30839d6cfc69f84b8c25d7e54eee1325f5b633c9b836'
image = pefile.PE(str(exe)).get_memory_mapped_image()
probe = str(root/'build/pc/Release/rf_vehicle_flight_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(0, 0x1000); u.mem_map(data, 0x200000); u.mem_map(stop, 4096); stack = data+0x1f0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
rd = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
rf = lambda a, n: struct.unpack('<%df' % n, u.mem_read(a, 4*n))
entity, info, mode, parent = data+0x1000, data+0x4000, data+0x5000, data+0x5100; player = [0]
def driven(m, a, s, c):
    esp = m.reg_read(UC_X86_REG_ESP); m.reg_write(UC_X86_REG_EAX, player[0]); m.reg_write(UC_X86_REG_EIP, rd(esp)); m.reg_write(UC_X86_REG_ESP, esp+4)
u.hook_add(UC_HOOK_CODE, driven, begin=0x48aa30, end=0x48aa30)
def call(at):
    u.mem_write(stack, w(stop, entity)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f); u.emu_start(at, stop, count=100000); assert u.reg_read(UC_X86_REG_EIP) == stop
def moves(): # the second half of 49f3c0, past the turning, in its own frame
    u.mem_write(stack, w(stop, entity)); u.reg_write(UC_X86_REG_ESP, stack-0xa0); u.reg_write(UC_X86_REG_ESI, entity); u.reg_write(UC_X86_REG_FPCW, 0x27f); u.emu_start(0x49f646, stop, count=100000); assert u.reg_read(UC_X86_REG_EIP) == stop
rng = random.Random(0x49f6c6); f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]
def basis(tilt):
    yaw = rng.uniform(-math.pi, math.pi); up = [rng.gauss(0, tilt), 1, rng.gauss(0, tilt)]; n = math.sqrt(sum(x*x for x in up)); up = [x/n for x in up]
    fwd = [math.sin(yaw), 0, math.cos(yaw)]; d = sum(a*b for a, b in zip(fwd, up)); fwd = [a-d*b for a, b in zip(fwd, up)]; n = math.sqrt(sum(x*x for x in fwd)); fwd = [x/n for x in fwd]
    return [up[1]*fwd[2]-up[2]*fwd[1], up[2]*fwd[0]-up[0]*fwd[2], up[0]*fwd[1]-up[1]*fwd[0], *up, *fwd]
cases, expect = [], []
for case in range(6000):
    o = [f32(x) for x in basis(rng.choice([0, .1, .8]))]; v = lambda s: [f32(rng.gauss(0, s)) for _ in range(3)]
    pos, vel = v(50), v(8); mass = f32(rng.choice([1500, 2500])); force = v(mass*5) if rng.random() < .2 else [0, 0, 0]; top, acc = f32(rng.uniform(4, 40)), f32(rng.uniform(4, 20)); sub = rng.random() < .5
    if sub: acc = f32(max(acc, top*.6))
    control = rng.random() < .8; ask = [f32(rng.choice([-1, 0, 1, rng.uniform(-1, 1)])) if control else 0 for _ in range(3)]; own = rng.random() < .5; dt = f32(rng.choice([1/60, 1/30, .02]))
    u.mem_write(entity, bytes(0x1800)); u.mem_write(info, bytes(0x800)); put = lambda at, *x: u.mem_write(entity+at, f(*x))
    u.mem_write(entity+0x294, w(info)); u.mem_write(entity+0x858, w(mode)); u.mem_write(entity+0x85c, w(parent)); u.mem_write(entity+0x1380, w(-1)); u.mem_write(entity+0x1a8, w(0x70)); u.mem_write(mode, w(1, 7 if sub else 9, 2, 2 if own else 3, 2, 2, 2, 2)); u.mem_write(parent, f(1, 0, 0, 0, 1, 0, 0, 0, 1))
    put(0x8c, mass*acc/((2 if sub else 1)*top)); put(0x98, mass); put(0xe4, *pos); put(0xfc, *o); put(0x120, *o); put(0x48, *o); put(0x7e0, *o); put(0x144, *vel); put(0x168, *force); put(0x1b0, dt); put(0x714, *ask)
    u.mem_write(info+0x5c, f(acc, 3, 3)); u.mem_write(info+0x50, f(top)); moves()
    cases.append(f(*pos, *o, *vel, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, *force, 0, 0, 0)+w(0)+f(mass, top, acc, 3, 3)+f(ask[2], ask[0], ask[1], 0, 0)+w(control, own)+f(dt)); expect.append((*rf(entity+0x144, 3), *rf(entity+0xf0, 3)))
out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout; worst = 0
assert len(out) == len(cases)*24
for n, want in enumerate(expect):
    got = struct.unpack_from('<6f', out, n*24); off = max(abs(x-y)/max(1, abs(y)) for x, y in zip(got, want)); worst = max(worst, off); assert off < 3e-5, (n, off, got, want)
print('vehicle flight PASS: %d steps, worst %.1e' % (len(expect), worst))
