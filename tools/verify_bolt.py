"""Compare electric arcs with RF.exe 48d300, 48ce10, 48d4b0 and 557d40, up to their drawing requests."""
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
probe = str(root/'build/pc/Release/rf_bolt_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(0, 0x1000); u.mem_map(data, 0x200000); u.mem_map(stop, 4096); stack = data+0x1f0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
rd = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
rf = lambda a, n: struct.unpack('<%df' % n, u.mem_read(a, 4*n))
bolt, target, curves, lists, points = (data+0x1000*i for i in range(1, 6)); state = {}
def back(m, eax=0, pop=0): esp = m.reg_read(UC_X86_REG_ESP); m.reg_write(UC_X86_REG_EAX, eax & 0xffffffff); m.reg_write(UC_X86_REG_EIP, rd(esp)); m.reg_write(UC_X86_REG_ESP, esp+4+pop)
def arg(m, i): return rd(m.reg_read(UC_X86_REG_ESP)+4+4*i)
def rand(m): state['seed'] = (state['seed']*0x343fd+0x269ec3) & 0xffffffff; back(m, state['seed'] >> 16 & 0x7fff)
def timer(m): state['ms'] = arg(m, 0); back(m, 0, 4)
def color(m): state['color'] = bytes(m.mem_read(arg(m, 0), 4)); back(m)
def corner(m): m.mem_write(arg(m, 0), bytes(m.mem_read(arg(m, 1), 12))); back(m)
def triangle(m): at = [rd(arg(m, 1)+4*i) for i in range(3)]; state['drawn'].append([rf(a, 3)+rf(a+0x1c, 2) for a in at]); back(m)
hooks = {0x57312d: rand, 0x436320: back, 0x40a0e0: lambda m: back(m, target), 0x4fa3f0: lambda m: back(m, state['strike']), 0x4fa360: timer, 0x50d000: color, 0x50d060: back, 0x518360: corner, 0x5159a0: triangle}
for at in hooks: u.hook_add(UC_HOOK_CODE, lambda m, a, s, c: hooks[a](m), begin=at, end=at)
def call(at, this, *args): u.mem_write(stack, w(stop, *args)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_ECX, this); u.reg_write(UC_X86_REG_FPCW, 0x27f); u.emu_start(at, stop, count=2000000); assert u.reg_read(UC_X86_REG_EIP) == stop
rng = random.Random(0x48d300); cases, expect = [], []
v = lambda n, r: [rng.uniform(-r, r) for _ in range(n)]
u.mem_write(0x17c7bcc, w(0x66))
for case in range(2000):
    seed = rng.getrandbits(32); strike = rng.randrange(2); state.update(seed=seed, strike=strike, ms=None, drawn=[], color=None)
    pos, up, across = v(3, 100), v(3, 4), rng.uniform(-4, 4); end, eye = [x+y for x, y in zip(pos, v(3, 12))], [x+y for x, y in zip(pos, v(3, 30))]; basis = v(9, 1)
    reach = [math.sqrt(sum(x*x for x in up)), abs(across)]; width, shake = rng.uniform(.01, .6), rng.uniform(0, .5); wait, life = sorted(v(1, 1)[0]+1 for _ in range(2)), sorted(rng.uniform(.02, 1) for _ in range(2))
    pieces, flags, rgba, seconds = rng.randrange(1, 12), rng.randrange(32), rng.getrandbits(32), rng.uniform(.005, .05); start, control = f(*pos), [f(*up), f(0, across, 0)]
    left = 0 if strike else rng.choice([rng.uniform(.06, .15), rng.uniform(.1, 1)]); strand = start+f(*v(9, 50)); offset, velocity = f(*v(6, 4)), f(*v(6, 4))
    raw = bytearray(0x18c); raw[4:0x10] = w(0xffffffff, 0xffffffff, 5); raw[0x10:0x1c] = start; raw[0x1c:0x28] = control[0]; raw[0x34:0x40] = control[1]; raw[0x40:0x58] = f(width, *wait, *life, shake); raw[0x58] = 1; raw[0x5c:0x6c] = w(flags, 0, 1, rgba); raw[0x184:0x18c] = f(*reach)
    for i in range(4):
        at = 0x70+0x44*i; raw[at:at+20] = f(left if not i else 0)+w(curves+0x80*i, pieces-1, 16, lists+0x80*i); raw[at+0x14:at+0x44] = offset+velocity
        u.mem_write(curves+0x80*i, strand+w(*[curves+0x80*i+12*k for k in range(4)])); u.mem_write(lists+0x80*i, w(*[points+0x100*i+12*k for k in range(16)]))
    u.mem_write(bolt, bytes(raw)); u.mem_write(target+0x3c, f(*end)+f(*basis)); u.mem_write(0x5a4014, f(seconds))
    call(0x48d300, bolt); first = state['seed']; after = (rf(bolt+0x70, 1)[0], bytes(u.mem_read(curves, 48)), bytes(u.mem_read(bolt+0x84, 48)))
    u.mem_write(data, f(*eye)); call(0x48d4b0, bolt, data)
    expect.append((first, state['seed'], after, state['drawn'], state['color'], strike, state['ms'], flags, pieces))
    cases.append(w(seed, strike)+f(seconds, *end, *basis, *eye)+start+control[0]+control[1]+f(*reach, width, *wait, *life, shake)+w(pieces, flags, 1, 500, rgba)+f(left)+strand+offset+velocity+bytes(100*3))
size = 488; out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout; whole = 8+size+8+65*24; assert len(out) == whole*len(cases), (len(out)/len(cases), whole)
worst = 0; shown = 0
def near(a, b): global worst; worst = max([worst]+[abs(x-y)/max(1, abs(y)) for x, y in zip(a, b)])
for n, (first, last, after, drawn, color, strike, ms, flags, pieces) in enumerate(expect):
    got = out[n*whole:(n+1)*whole]; assert struct.unpack_from('<2I', got) == (first, last), n
    assert not strike or struct.unpack_from('<i', got, 88)[0] == 1000+ms or ms <= 0, n
    at = 96; near(struct.unpack_from('<f', got, at), [after[0]]); near(struct.unpack_from('<12f', got, at+4), struct.unpack('<12f', after[1])); near(struct.unpack_from('<12f', got, at+52), struct.unpack('<12f', after[2]))
    at = 8+size; count = struct.unpack_from('<I', got, at)[0]; assert count == (pieces+1 if drawn else 0) and len(drawn) == 2*(count-1 if count else 0), (n, count, pieces, len(drawn))
    if not count: continue
    assert got[at+4:at+8] == color, (n, got[at+4:at+8], color); pairs = [struct.unpack_from('<6f', got, at+8+24*i) for i in range(count)]; shown += 1
    for i in range(count-1):
        a, b = pairs[i], pairs[i+1]; down = 1.0 if i else 0.0 # all but the first piece repeat the picture's last row
        want = [[b[0:0]]]; mine = [(a[3:], 1, down), (b[3:], 1, 1), (b[:3], 0, 1), (a[3:], 1, down), (b[:3], 0, 1), (a[:3], 0, down)]
        for (p, s, t), q in zip(mine, drawn[2*i]+drawn[2*i+1]): near(p, q[:3]); assert q[3:] == (s, t), (n, i, q, s, t)
assert worst < 2e-6, worst
print('bolt PASS: %d ticks, %d ribbons, worst %.1e' % (len(cases), shown, worst))
