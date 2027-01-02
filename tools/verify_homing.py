"""Compare how a missile with a target turns, and when it gives up, with RF.exe 4c69a0/4c6f60."""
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
probe = str(root/'build/pc/Release/rf_homing_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(0, 0x1000); u.mem_map(data, 0x200000); u.mem_map(stop, 4096); stack = data+0x1f0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
rd = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
rf = lambda a, n: struct.unpack('<%df' % n, u.mem_read(a, 4*n))
weapon, info, target = data+0x1000, data+0x3000, data+0x5000
def back(m, eax=0): esp = m.reg_read(UC_X86_REG_ESP); m.reg_write(UC_X86_REG_EAX, eax & 0xffffffff); m.reg_write(UC_X86_REG_EIP, rd(esp)); m.reg_write(UC_X86_REG_ESP, esp+4)
ended = []
hooks = {0x40a0e0: lambda m: back(m, target), 0x5735cd: back, 0x4c91b0: lambda m: back(m, 1), 0x48ab40: lambda m: (ended.append(1), back(m))}
for at in hooks: u.hook_add(UC_HOOK_CODE, lambda m, a, s, c: hooks[a](m), begin=at, end=at)
rng = random.Random(0x4c69a0); f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]
cases, expect = [], []
for case in range(6000):
    here = [f32(rng.uniform(-100, 100)) for _ in range(3)]; speed = rng.choice([7, 20, 60]); way = [rng.gauss(0, 1) for _ in range(3)]; n = math.sqrt(sum(x*x for x in way))
    velocity = [f32(x/n*speed) for x in way]; n = math.sqrt(sum(x*x for x in velocity)); reach = rng.choice([1, 2, 3, 30]); there = [f32(x+v/n*reach*rng.random()+rng.gauss(0, reach/3)) for x, v in zip(here, velocity)]
    turn, dt = f32(rng.choice([2, 5, 12])), f32(rng.choice([1/60, 1/30, .02]))
    u.mem_write(weapon, bytes(0x400)); u.mem_write(weapon+0x294, w(info)); u.mem_write(weapon+0x2e8, w(9)); u.mem_write(weapon+0x29c, f(5)); u.mem_write(weapon+0x34, f(10)); u.mem_write(weapon+0x3c, f(*here)); u.mem_write(weapon+0x60, f(*[x/n for x in velocity])); u.mem_write(weapon+0x144, f(*velocity))
    u.mem_write(info+0x264, w(0x800000)); u.mem_write(info+0xb0, f(10)); u.mem_write(info+0x130, f(turn)); u.mem_write(info+0x52c, w(3)); u.mem_write(target+0x3c, f(*there)); u.mem_write(0x5a4014, f(dt)); ended.clear()
    u.mem_write(stack, w(stop, weapon)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f); u.emu_start(0x4c69a0, stop, count=100000); assert u.reg_read(UC_X86_REG_EIP) == stop
    cases.append(f(*here, *velocity, *there, turn, dt)); expect.append((rf(weapon+0x144, 3), len(ended)))
out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout; worst = 0
for n, (want, burst) in enumerate(expect):
    got = struct.unpack_from('<3fI', out, n*16); worst = max([worst]+[abs(x-y)/max(1, abs(y)) for x, y in zip(got, want)]); assert got[3] == burst, (n, got, want, burst)
assert worst < 3e-7, worst
print('homing PASS: 6000 steps, %d bursts, worst %.1e' % (sum(b for _, b in expect), worst))
