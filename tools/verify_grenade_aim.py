"""Compare how characters throw grenades with RF.exe 409340, up to its request to 4c77a0."""
import hashlib, math, random, struct, subprocess, sys
from pathlib import Path
import pefile
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/'local/python'))
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_EIP, UC_X86_REG_EAX, UC_X86_REG_ECX, UC_X86_REG_FPCW
exe = root/'Installed_Game/RF.exe'
assert hashlib.sha256(exe.read_bytes()).hexdigest() == 'b8fb9ab4c9bfc6f2868c30839d6cfc69f84b8c25d7e54eee1325f5b633c9b836'
image = pefile.PE(str(exe)).get_memory_mapped_image()
probe = str(root/'build/pc/Release/rf_grenade_aim_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(0, 0x1000); u.mem_map(data, 0x200000); u.mem_map(stop, 4096); stack = data+0x1f0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
rd = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
rf = lambda a, n: struct.unpack('<%df' % n, u.mem_read(a, 4*n))
ai, entity, target, state = data+0x1000, data+0x2000, data+0x5000, {}
def back(m, eax=0): esp = m.reg_read(UC_X86_REG_ESP); m.reg_write(UC_X86_REG_EAX, eax & 0xffffffff); m.reg_write(UC_X86_REG_EIP, rd(esp)); m.reg_write(UC_X86_REG_ESP, esp+4)
def made(m):
    weapon, handle, at, way, alternate, extra = struct.unpack('<6I', m.mem_read(m.reg_read(UC_X86_REG_ESP)+4, 24)); assert (weapon, handle, at, alternate, extra) == (5, 77, entity+0x7d4, 0, 0)
    state['way'] = rf(way+24, 3); back(m, data+0x7000)
hooks = {0x42a8e0: back, 0x4fa3f0: lambda m: back(m, m.reg_read(UC_X86_REG_ECX) == ai+0x220), 0x4fa3e0: back, 0x40a0e0: lambda m: back(m, target), 0x57312d: lambda m: back(m, state['draw']), 0x4c77a0: made}
for at in hooks: u.hook_add(UC_HOOK_CODE, lambda m, a, s, c: hooks[a](m), begin=at, end=at)
u.mem_write(0x872118, w(5)); u.mem_write(0x872448, w(40)); u.mem_write(0x85cd08+1360*5+0x264, w(0x400)); rng = random.Random(0x409340); f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]
def norm(v): n = math.sqrt(sum(x*x for x in v)); return [x/n for x in v]
def cross(a, b): return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]
cases, expect = [], []
for case in range(4000):
    forward = norm([rng.gauss(0, 1), rng.gauss(0, .3), rng.gauss(0, 1)]); right = norm(cross([0, 1, 0], forward)); look = [f32(x) for x in right+cross(forward, right)+forward]
    here = [f32(rng.uniform(-100, 100)) for _ in range(3)]; there = [f32(x+rng.choice([3, 20, 60])*rng.uniform(-1, 1)) for x in here]; state['draw'] = rng.randrange(32768)
    u.mem_write(ai, w(entity, 5)); u.mem_write(ai+0x2c0, w(9)); u.mem_write(entity+0x2c, w(77)); u.mem_write(entity+0x3c, f(*here)); u.mem_write(target+0x3c, f(*there)); u.mem_write(entity+0x7e0, f(*look)); u.mem_write(data+0x7298, w(5)); u.mem_write(data+0x72a8, w(0))
    u.mem_write(stack, w(stop, ai)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f); u.emu_start(0x409340, stop, count=100000); assert u.reg_read(UC_X86_REG_EIP) == stop and rd(data+0x72a8) == 0x10
    cases.append(f(*look, *here, *there)+w(state['draw'])); expect.append(state.pop('way'))
out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout; worst = 0
for n, want in enumerate(expect): worst = max([worst]+[abs(x-y) for x, y in zip(struct.unpack_from('<3f', out, n*12), want)])
assert worst < 2e-7, worst
print('grenade aim PASS: 4000 throws, all going off at a touch, worst %.1e' % worst)
