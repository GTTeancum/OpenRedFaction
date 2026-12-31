"""Compare what a piercing round does at a wall with RF.exe: ricochet 4c9d30, exit 498740, power 4c9bf0."""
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
u = Uc(UC_ARCH_X86, UC_MODE_32); u.mem_map(0x400000, (len(image)+4095)//4096*4096)
for at in range(0, len(image), 0x100000): u.mem_write(0x400000+at, image[at:at+0x100000])
data, stop = 0x30000000, 0x3fff0000
u.mem_map(data, 0x100000); u.mem_map(stop, 4096)
stack, thread, shot, info, spot = data+0xf0000, data+0x1000, data+0x4000, data+0x8000, data+0xc000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
def hook(m, address, size, context):
    esp = m.reg_read(UC_X86_REG_ESP); back, = struct.unpack('<I', m.mem_read(esp, 4)); value = thread
    m.reg_write(UC_X86_REG_EAX, value); m.reg_write(UC_X86_REG_ESP, esp+4); m.reg_write(UC_X86_REG_EIP, back)
u.hook_add(UC_HOOK_CODE, hook, begin=0x577eef, end=0x577eef)
u.mem_write(0x4987b0, b'\xd9\x05'+w(spot+0x100)+b'\xc3') # exit distance: given
u.mem_write(0x48a230, b'\xc2\x04\x00'); u.mem_write(shot+0x294, w(info))
rng = random.Random(0x4c9bf0); commands, expected, count = [], [], [0, 0, 0]
def unit():
    v = [rng.gauss(0, 1) for _ in range(3)]; s = math.sqrt(sum(x*x for x in v)); return [x/s for x in v]
def run(at, *args):
    u.mem_write(stack, w(stop, *args)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(at, stop, count=200000); assert u.reg_read(UC_X86_REG_EIP) == stop
    return u.reg_read(UC_X86_REG_EAX) & 255
for case in range(9000):
    kind, seed = case % 3, rng.getrandbits(32); u.mem_write(thread+0x14, w(seed)); out = f(0, 0, 0)
    if kind == 0:
        v, n, c = [x*rng.uniform(20, 900) for x in unit()], unit(), rng.choice((-1, .7071, rng.random()))
        if sum(a*b for a, b in zip(v, n)) > 0: n = [-x for x in n]
        u.mem_write(shot+0x144, f(*v)); u.mem_write(shot+0x1c0, f(*n)); u.mem_write(info+0x280, f(c))
        done = run(0x4c9d30, shot); values = v+n+[c]
        if done: out = bytes(u.mem_read(shot+0x144, 12))
    elif kind == 1:
        n, p, d = unit(), [rng.uniform(-50, 50) for _ in range(3)], [x*rng.uniform(.1, 3) for x in unit()]
        plane = n+[-sum(a*b for a, b in zip(n, p))-rng.uniform(-.5, 2)]; u.mem_write(spot, f(*plane, *p, *d)); u.mem_write(spot+0x80, f(0))
        done = run(0x498740, spot+16, spot+28, spot, spot+0x80); values = plane+p+d
        if done: out = bytes(u.mem_read(spot+0x80, 4))+f(0, 0)
    else:
        power, depth = rng.choice((0, rng.uniform(.01, 4))), rng.uniform(.02, 4); values = [power, depth]
        u.mem_write(shot+0x144, f(100, 0, 0)); u.mem_write(shot+0x2f0, f(power)); u.mem_write(shot+0x1d0, w(2)); u.mem_write(info+0x264, w(0x80000000)); u.mem_write(info+0x268, w(1)); u.mem_write(spot+0x100, f(depth))
        run(0x4c9bf0, shot, spot, spot+0x200, spot+0x204, spot+0x300); done = not u.mem_read(spot+0x200, 1)[0]; out = bytes(u.mem_read(shot+0x2f0, 4))+f(0, 0)
    count[kind] += bool(done); expected.append(w(done)+out+bytes(u.mem_read(thread+0x14, 4))); commands.append(w(kind, seed)+f(*(values+[0]*10)[:10]))
out = subprocess.check_output([str(root/'build/pc/Release/rf_round_wall_probe.exe')], input=b''.join(commands)); worst = 0
for n, want in enumerate(expected):
    a, b = struct.unpack('<I3fI', out[n*20:n*20+20]), struct.unpack('<I3fI', want); assert (a[0], a[4]) == (b[0], b[4]), (n, a, b)
    for x, y in zip(a[1:4], b[1:4]): worst = max(worst, abs(x-y)/max(1, abs(y))); assert abs(x-y) <= 2e-6*max(1, abs(y)), (n, a, b)
print(dict(result='PASS', cases=len(expected), ricochets=count[0], exits=count[1], pierced=count[2], worst=worst))
