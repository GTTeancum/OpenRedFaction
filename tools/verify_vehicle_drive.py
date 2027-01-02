"""Compare how a Jeep, APC or Driller steers, accelerates, slides and coasts with RF.exe 49e180/49e9f0."""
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
probe = str(root/'build/pc/Release/rf_vehicle_drive_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(0, 0x1000); u.mem_map(data, 0x200000); u.mem_map(stop, 4096); stack = data+0x1f0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
rd = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
rf = lambda a, n: struct.unpack('<%df' % n, u.mem_read(a, 4*n))
entity, info = data+0x1000, data+0x4000; player = [0]
def driven(m, a, s, c):
    esp = m.reg_read(UC_X86_REG_ESP); m.reg_write(UC_X86_REG_EAX, player[0]); m.reg_write(UC_X86_REG_EIP, rd(esp)); m.reg_write(UC_X86_REG_ESP, esp+4)
u.hook_add(UC_HOOK_CODE, driven, begin=0x48aa30, end=0x48aa30)
def call(at):
    u.mem_write(stack, w(stop, entity)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f); u.emu_start(at, stop, count=100000); assert u.reg_read(UC_X86_REG_EIP) == stop
rng = random.Random(0x49e9f0); f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]
def basis(tilt):
    yaw = rng.uniform(-math.pi, math.pi); up = [rng.gauss(0, tilt), 1, rng.gauss(0, tilt)]; n = math.sqrt(sum(x*x for x in up)); up = [x/n for x in up]
    fwd = [math.sin(yaw), 0, math.cos(yaw)]; d = sum(a*b for a, b in zip(fwd, up)); fwd = [a-d*b for a, b in zip(fwd, up)]; n = math.sqrt(sum(x*x for x in fwd)); fwd = [x/n for x in fwd]
    return [up[1]*fwd[2]-up[2]*fwd[1], up[2]*fwd[0]-up[0]*fwd[2], up[0]*fwd[1]-up[1]*fwd[0], *up, *fwd]
cases, expect = [], []
for case in range(8000):
    o = [f32(x) for x in basis(rng.choice([0, .1, .5]))]; v = lambda s: [f32(rng.gauss(0, s)) for _ in range(3)]
    pos, vel = v(50), v(5) if rng.random() < .9 else [0, 0, 0]; mass = f32(rng.choice([500, 2000, 8000])); inv = [f32(rng.uniform(.3, 3)/mass) for _ in range(3)]
    mom = v(mass*.5); force, torque = v(mass*10), v(mass*2); top, acc, turn, twist = (f32(rng.uniform(*r)) for r in ((5, 25), (3, 15), (.5, 3), (1, 6)))
    gravity = f32(9.8); grounded = rng.random() < .8; ground = [f32(x) for x in v(2)] if grounded and rng.random() < .3 else [0, 0, 0]; traction = f32(rng.uniform(.2, 1.5)) if grounded else 0
    control = rng.random() < .8; throttle, steer = (f32(rng.choice([-1, 0, 1, rng.uniform(-1, 1)])) for _ in range(2)); jeep = rng.random() < .5; player[0] = int(control and rng.random() < .5); dt = f32(rng.choice([1/60, 1/30, .02])); frozen = rng.random() < .05
    if not control: throttle = 0
    local = [inv[0], 0, 0, 0, inv[1], 0, 0, 0, inv[2]]; world = [sum(o[3*a+i]*inv[a]*o[3*a+j] for a in range(3)) for i in range(3) for j in range(3)]
    u.mem_write(entity, bytes(0x1800)); u.mem_write(info, bytes(0x800)); put = lambda at, *x: u.mem_write(entity+at, f(*x))
    u.mem_write(entity+0x294, w(info)); u.mem_write(entity+0x1a8, w(0x4000 | (0x1000000 if frozen else 0))); u.mem_write(entity+0x520, w(4 if control else 1)); u.mem_write(entity+0x1380, w(2 if grounded else -1)); u.mem_write(0x649f60+2*28, f(traction))
    put(0x8c, mass*acc/top); put(0x98, mass); put(0x9c, *local); put(0xc0, *world); put(0xe4, *pos); put(0xfc, *o); put(0x144, *vel); put(0x15c, *mom); put(0x168, *force); put(0x174, *torque); put(0x1b0, dt); put(0x70c, steer); put(0x71c, throttle); put(0x8a0, *ground)
    u.mem_write(info+0x5c, f(acc, turn, twist)); u.mem_write(info+0x724, w(0x400000 if jeep else 0))
    call(0x49e180); call(0x49e9f0)
    cases.append(f(*pos, *o, *vel, *mom, *local, *force, *torque)+w(frozen)+f(mass, top, acc, turn, twist, gravity, 0)+f(throttle, steer)+w(control, jeep and player[0])+w(grounded)+f(traction, *ground, 0, 0, 0, 0, 0, 0)+f(dt))
    expect.append((rf(entity+0xf0, 3), rf(entity+0x120, 9), rf(entity+0x144, 3), rf(entity+0x15c, 3), rf(entity+0x150, 3), mass))
out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout; worst = 0
assert len(out) == len(cases)*84
for n, (p, o, v, m, a, mass) in enumerate(expect):
    got = struct.unpack_from('<21f', out, n*84); want = (*p, *o, *v, *(x/mass for x in m), *a); got = (*got[:15], *(x/mass for x in got[15:18]), *got[18:])
    off = max(abs(x-y)/max(1, abs(y)) for x, y in zip(got, want)); worst = max(worst, off); assert off < 3e-5, (n, off, got, want)
print('vehicle drive PASS: %d steps, worst %.1e' % (len(expect), worst))
