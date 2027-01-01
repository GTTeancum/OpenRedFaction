"""Compare the Rail Driver's trail with RF.exe 4c2570, 4c2430 and 4c2650, up to its requests to 517110."""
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
probe = str(root/'build/pc/Release/rf_rail_trail_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(0, 0x1000); u.mem_map(data, 0x200000); u.mem_map(stop, 4096); stack = data+0x1f0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
rd = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
rf = lambda a, n: struct.unpack('<%df' % n, u.mem_read(a, 4*n))
state = {}
def back(m, eax=0): esp = m.reg_read(UC_X86_REG_ESP); m.reg_write(UC_X86_REG_EAX, eax & 0xffffffff); m.reg_write(UC_X86_REG_EIP, rd(esp)); m.reg_write(UC_X86_REG_ESP, esp+4)
def triangle(m):
    a = struct.unpack('<6I', m.mem_read(m.reg_read(UC_X86_REG_ESP)+4, 24)); assert (a[1], a[4]) == (3, 0x110c42), [hex(x) for x in a]
    assert rf(a[3], 6) == (.5, 1, 1, 0, 0, 0); state['drawn'].append((rf(a[2], 9), bytes(m.mem_read(a[5], 4)))); back(m)
hooks = {0x40a0e0: lambda m: back(m, state['flying']), 0x517110: triangle, 0x5735cd: back}
for at in hooks: u.hook_add(UC_HOOK_CODE, lambda m, a, s, c: hooks[a](m), begin=at, end=at)
def call(at, *args): u.mem_write(stack, w(stop, *args)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f); u.emu_start(at, stop, count=200000); assert u.reg_read(UC_X86_REG_EIP) == stop
def norm(v): n = math.sqrt(sum(x*x for x in v)); return [x/n for x in v]
rng = random.Random(0x4c2570); cases, expect = [], []
for case in range(1500):
    muzzle = [rng.uniform(-100, 100) for _ in range(3)]; direction = norm([rng.gauss(0, 1) for _ in range(3)]); speed = rng.uniform(50, 500); seconds = rng.uniform(.008, .05); steps, flying = rng.randrange(60), rng.randrange(40)
    u.mem_write(data, f(*muzzle, *direction)); u.mem_write(0x5a4014, f(seconds)); call(0x4c23e0); call(0x4c2570, 7, data, data+12, *struct.unpack('<I', f(speed)))
    for i in range(steps): state['flying'] = int(i < flying); call(0x4c2430)
    state['drawn'] = []; call(0x4c2650); expect.append(state['drawn']); cases.append(f(*muzzle, *direction, speed, seconds)+w(steps, flying))
out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout; assert len(out) == 80*len(cases); shown = 0
for n, want in enumerate(expect):
    alive = struct.unpack_from('<I', out, 80*n)[0]; assert alive == (len(want) == 2), n
    if not alive: continue
    shown += 1
    for i in range(2): assert struct.unpack_from('<9f', out, 80*n+4+36*i) == want[i][0], (n, i, struct.unpack_from('<9f', out, 80*n+4+36*i), want[i][0]); assert out[80*n+76:80*n+80] == want[i][1], n
print('rail trail PASS: %d trails, %d over' % (shown, len(cases)-shown))
