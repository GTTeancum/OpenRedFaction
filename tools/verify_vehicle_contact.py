"""Compare how a Jeep, APC or Driller bounces off and turns away from what its hull meets with RF.exe 49d330."""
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
probe = str(root/'build/pc/Release/rf_vehicle_contact_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(0, 0x1000); u.mem_map(data, 0x200000); u.mem_map(stop, 4096); stack = data+0x1f0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
rd = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
rf = lambda a, n: struct.unpack('<%df' % n, u.mem_read(a, 4*n))
entity, info = data+0x1000, data+0x4000
def call(at):
    u.mem_write(stack, w(stop, entity)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f); u.emu_start(at, stop, count=100000); assert u.reg_read(UC_X86_REG_EIP) == stop
rng = random.Random(0x49d330); f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]
def basis(tilt):
    yaw = rng.uniform(-math.pi, math.pi); up = [rng.gauss(0, tilt), 1, rng.gauss(0, tilt)]; n = math.sqrt(sum(x*x for x in up)); up = [x/n for x in up]
    fwd = [math.sin(yaw), 0, math.cos(yaw)]; d = sum(a*b for a, b in zip(fwd, up)); fwd = [a-d*b for a, b in zip(fwd, up)]; n = math.sqrt(sum(x*x for x in fwd)); fwd = [x/n for x in fwd]
    return [up[1]*fwd[2]-up[2]*fwd[1], up[2]*fwd[0]-up[0]*fwd[2], up[0]*fwd[1]-up[1]*fwd[0], *up, *fwd]
cases, expect = [], []
for case in range(6000):
    o = [f32(x) for x in basis(rng.choice([0, .1, .5]))]; v = lambda s: [f32(rng.gauss(0, s)) for _ in range(3)]
    pos, vel = v(50), v(5); mass = f32(rng.choice([500, 2000, 8000])); inv = [f32(rng.uniform(.3, 3)/mass) for _ in range(3)]; mom = v(mass*.5); bounce = f32(rng.choice([0, .1, .4]))
    local = [inv[0], 0, 0, 0, inv[1], 0, 0, 0, inv[2]]; world = [f32(sum(o[3*a+i]*inv[a]*o[3*a+j] for a in range(3))) for i in range(3) for j in range(3)]; spin = [sum(mom[k]*world[3*k+i] for k in range(3)) for i in range(3)]
    at = [f32(x+y) for x, y in zip(pos, v(1.5))]; n = [rng.gauss(0, 1) for _ in range(3)]; d = math.sqrt(sum(x*x for x in n)); n = [f32(x/d) for x in n]
    u.mem_write(entity, bytes(0x1800)); u.mem_write(info, bytes(0x800)); put = lambda at, *x: u.mem_write(entity+at, f(*x))
    u.mem_write(entity+0x294, w(info)); u.mem_write(entity+0x1a8, w(0x4000)); u.mem_write(entity+0x1380, w(2)); u.mem_write(entity+0x1d0, w(2))
    put(0x88, bounce, 0, .5); put(0x98, mass); put(0x9c, *local); put(0xc0, *world); put(0xe4, *pos); put(0xfc, *o); put(0x144, *vel); put(0x150, *spin); put(0x15c, *mom); put(0x1b4, *at); put(0x1c0, *n)
    call(0x49d330)
    cases.append(f(*pos, *o, *vel, *mom, *local, 0, 0, 0, 0, 0, 0)+w(0)+f(mass, 1, 1, 1, 1, 9.8, bounce)+f(.5, *at, *n, 0, 0, 0, 0)); expect.append((rf(entity+0x144, 3), rf(entity+0x15c, 3), mass, vel))
out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout; worst, pushed = 0, 0
assert len(out) == len(cases)*28
for n, (v, m, mass, before) in enumerate(expect):
    got = struct.unpack_from('<7f', out, n*28); want = (*v, *(x/mass for x in m)); got = (*got[:3], *(x/mass for x in got[3:6])); pushed += tuple(before) != v
    off = max(abs(x-y)/max(1, abs(y)) for x, y in zip(got, want)); worst = max(worst, off); assert off < 3e-5, (n, off, got, want)
print('vehicle contact PASS: %d contacts, %d pushed away, worst %.1e' % (len(expect), pushed, worst))
