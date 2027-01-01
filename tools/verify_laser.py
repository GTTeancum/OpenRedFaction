"""Compare the streaks of slugs with RF.exe 555dc0, up to its request to 50df80."""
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
probe = str(root/'build/pc/Release/rf_laser_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(0, 0x1000); u.mem_map(data, 0x200000); u.mem_map(stop, 4096); stack = data+0x1f0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
rd = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
rf = lambda a, n: struct.unpack('<%df' % n, u.mem_read(a, 4*n))
state = {}
def polygon(m):
    esp = m.reg_read(UC_X86_REG_ESP); ret, count, pointers, flags, mode = struct.unpack('<5I', m.mem_read(esp, 20)); assert (count, flags, mode) == (4, 0xd, 0x10c41)
    state['drawn'] = [rf(rd(pointers+4*i), 6)+rf(rd(pointers+4*i)+28, 2) for i in range(4)]; m.reg_write(UC_X86_REG_ESP, esp+4); m.reg_write(UC_X86_REG_EIP, ret)
u.hook_add(UC_HOOK_CODE, lambda m, a, s, c: polygon(m), begin=0x50df80, end=0x50df80)
def call(at, *args): u.mem_write(stack, w(stop, *args)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f); u.emu_start(at, stop, count=200000); assert u.reg_read(UC_X86_REG_EIP) == stop
def norm(v): n = math.sqrt(sum(x*x for x in v)); return [x/n for x in v]
rng = random.Random(0x555dc0); cases, expect = [], []
for case in range(3000):
    origin = [rng.uniform(-50, 50) for _ in range(3)]; scale = (1., 1.3333333, rng.choice([1., .5]))
    a = norm([rng.gauss(0, 1) for _ in range(3)]); b = [rng.gauss(0, 1) for _ in range(3)]; t = sum(x*y for x, y in zip(a, b)); b = norm([y-t*x for x, y in zip(a, b)])
    c = [b[1]*a[2]-b[2]*a[1], b[2]*a[0]-b[0]*a[2], b[0]*a[1]-b[1]*a[0]]; matrix = [v*s for r, s in zip((c, b, a), scale) for v in r]
    z = rng.choice([rng.uniform(-2, 5), rng.uniform(1, 40)]); head = [o+z*n+rng.uniform(-.8, .8)*z*q+rng.uniform(-.6, .6)*z*r for o, n, q, r in zip(origin, a, c, b)]
    reach = rng.choice([.01, .3, 4, 15]); tail = [h+d*reach for h, d in zip(head, norm([rng.gauss(0, 1) for _ in range(3)]))]; widths = [rng.choice([0, rng.uniform(0, .3)]) for _ in range(2)]
    far = rng.randrange(2); clip = w(1, 1, far)+f(rng.uniform(10, 50)); projection = w(1)+f(0, 320, 240)+w(0, 0)
    camera = bytearray(328); camera[48:60] = f(*scale); camera[232:] = f(*origin, *matrix, .98)+w(1)+clip+projection
    for at, v in ((0x17c7bcc, w(0x66)), (0x17c7c18, bytes(4)), (0x1818690, f(*origin)), (0x18186c8, f(*matrix)), (0x1818b48, f(*scale)), (0x1818b7c, f(.98)), (0x5a4d18, bytes([1, 1])), (0x1818b65, bytes([far])), (0x1818b6c, clip[12:]),
        (0x5a445a, projection[:1]), (0x1e652e8, projection[4:8]), (0x1818a5c, projection[8:12]), (0x1818a24, projection[12:16]), (0x17c7bec, projection[16:24]), (data, f(*head, *tail))): u.mem_write(at, v)
    state['drawn'] = None; call(0x555dc0, data, *struct.unpack('<I', f(widths[0])), data+12, *struct.unpack('<I', f(widths[1])), 0x10c41, 0)
    expect.append(state['drawn']); cases.append(bytes(camera)+f(*head, widths[0], *tail, widths[1]))
out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout; assert len(out) == 132*len(cases); worst = 0; shown = 0
for n, want in enumerate(expect):
    count = struct.unpack_from('<I', out, 132*n)[0]; assert count == (4 if want else 0), (n, count, want)
    if not want: continue
    shown += 1
    for i, v in enumerate(want):
        have = struct.unpack_from('<8f', out, 132*n+4+32*i); assert have[:3] == v[:3] and have[6:] == v[6:], (n, i, have, v); assert have[5] == v[5]; length = math.dist(want[0][3:5], want[2][3:5]); worst = max([worst]+[abs(x-y)/max(1, length) for x, y in zip(have[3:5], v[3:5])]) # by the streak's length
assert worst < 1e-5, worst
print('laser PASS: %d streaks, %d hidden, worst %.1e' % (shown, len(cases)-shown, worst))
