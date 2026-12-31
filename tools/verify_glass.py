"""Compare breakable-glass reconstruction with RF.exe 492530, 491f50 and 491490."""
import hashlib, json, math, random, struct, subprocess, sys
from pathlib import Path
import pefile
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/'local/python'))
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_EIP, UC_X86_REG_EAX, UC_X86_REG_FPCW, UC_X86_REG_ECX
exe = root/'Installed_Game/RF.exe'
assert hashlib.sha256(exe.read_bytes()).hexdigest() == 'b8fb9ab4c9bfc6f2868c30839d6cfc69f84b8c25d7e54eee1325f5b633c9b836'
image = pefile.PE(str(exe)).get_memory_mapped_image()
probe = str(root/'build/pc/Release/rf_glass_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(data, 0x100000); u.mem_map(stop, 4096)
stack = data+0xf0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
seed = 0; timers = {}
def ret(value=None, pop=0):
    esp = u.reg_read(UC_X86_REG_ESP)
    back, = struct.unpack('<I', u.mem_read(esp, 4))
    if value is not None: u.reg_write(UC_X86_REG_EAX, value)
    u.reg_write(UC_X86_REG_ESP, esp+4+pop); u.reg_write(UC_X86_REG_EIP, back)
hit = None
def hook(m, address, size, context):
    global seed
    if address == 0x57312d:                       # thread-local CRT rand
        seed = (seed*0x343fd+0x269ec3) & 0xffffffff; ret(seed >> 16 & 0x7fff)
    elif address == 0x4fa360:                     # timer set(ms): record, no clock
        esp = m.reg_read(UC_X86_REG_ESP); timers[m.reg_read(UC_X86_REG_ECX)] = struct.unpack('<i', m.mem_read(esp+4, 4))[0]; ret(0, 4)
    elif address == 0x4fa3e0: timers[m.reg_read(UC_X86_REG_ECX)] = None; ret(0)
    elif address == 0x4917f0:                     # solid query: supply the contact
        esp = m.reg_read(UC_X86_REG_ESP); out, = struct.unpack('<I', m.mem_read(esp+16, 4))
        m.mem_write(out, w(face, 0)+f(*hit)); ret(1)
    elif address == 0x490b30: broken.append(1); ret(0)
    elif address == 0x4ce080: ret(0)
for a in (0x57312d, 0x4fa360, 0x4fa3e0, 0x4917f0, 0x490b30, 0x4ce080): u.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
def call(address, *args):
    u.mem_write(stack, w(stop)+b''.join(args)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(address, stop, count=4000000); assert u.reg_read(UC_X86_REG_EIP) == stop, hex(address)
face, room, world, pool = data+0x1000, data+0x2000, data+0x3000, data+0x10000
rng = random.Random(0x492530)
def unit(v): n = math.sqrt(sum(x*x for x in v)); return [x/n for x in v]
def cross(a, b): return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]
f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]
u.mem_write(0x6460e8, w(world)); u.mem_write(world, bytes(0x200)); u.mem_write(room, bytes(0x200))
def close(a, b, scale=1.0): return abs(a-b) <= 4e-6*max(1.0, abs(a), abs(b), scale)
# Panes: thrown pieces with and without a shot direction.
panes = []; expected = []; worst = 0.0
for case in range(160):
    a = unit([rng.gauss(0, 1) for _ in range(3)]); b = unit(cross(a, unit([rng.gauss(0, 1) for _ in range(3)])))
    if case % 3 == 0: a, b = [1.0, 0, 0], [0, 1.0, 0]
    la, lb = rng.uniform(.1, 6), rng.uniform(.1, 5); o = [rng.uniform(-60, 60) for _ in range(3)]
    n = unit(cross(b, a)) if case & 1 else unit(cross(a, b))
    if not case & 1: a, b, la, lb = b, a, lb, la
    n = [-x for x in cross(a, b)]                 # face loop v0,v1=+b,v2,v3=+a
    v = [o, [o[k]+b[k]*lb for k in range(3)], [o[k]+b[k]*lb+a[k]*la for k in range(3)], [o[k]+a[k]*la for k in range(3)]]
    v = [[f32(x) for x in p] for p in v]; n = [f32(x) for x in n]
    uv = [[0, 0], [0, 1.5], [2.25, 1.5], [2.25, 0]]; uv = [[f32(x+.125) for x in p] for p in uv]
    point = [f32(o[k]+a[k]*la*rng.random()+b[k]*lb*rng.random()) for k in range(3)]
    direction = [f32(x) for x in unit([rng.gauss(0, 1) for _ in range(3)])]; directed = case % 4 != 3; seed0 = rng.getrandbits(32)
    panes.append(b''.join(f(*p) for p in v)+b''.join(f(*p) for p in uv)+f(*n)+f(*point)+f(*direction)+w(directed, seed0))
    edges = [data+0x4000+i*0x40 for i in range(4)]
    for i in range(4):
        u.mem_write(data+0x5000+i*0x40, f(*v[i]))
        u.mem_write(edges[i], w(data+0x5000+i*0x40)+f(*uv[i], 0, 0)+w(edges[(i+1) % 4], edges[(i-1) % 4]))
    lo = [min(p[k] for p in v) for k in range(3)]; hi = [max(p[k] for p in v) for k in range(3)]
    u.mem_write(face, bytes(0x80)); u.mem_write(face, f(*n, -sum(n[k]*o[k] for k in range(3)), *lo, *hi)); u.mem_write(face+0x40, w(edges[0], room))
    u.mem_write(data+0x6000, f(*point)+f(*direction))
    # 492e30 free ring in creation order, empty room lists.
    u.mem_write(pool, bytes(0xc8*384))
    for i in range(384): u.mem_write(pool+i*0xc8, w(pool+(i+1) % 384*0xc8, pool+(i-1) % 384*0xc8))
    u.mem_write(0x780ea4, w(pool)); u.mem_write(0x782734, w(0, 0)); u.mem_write(0x782510, bytes(8)); timers.clear(); seed = seed0
    call(0x492530, w(face, data+0x6000, data+0x600c if directed else 0, room))
    count, = struct.unpack('<I', u.mem_read(0x782734, 4)); rows = []
    for i in range(count):
        raw = bytes(u.mem_read(pool+i*0xc8, 0xc8)); base = pool+i*0xc8; g = struct.unpack('<50f', raw); k = struct.unpack('<50i', raw)
        delay = timers.get(base+0x6c)
        rows.append((g[2:5]+g[5:14]+(g[16:19] if delay is None else (0.0,)*3)+g[19:22]+(g[22], g[23]), k[24], (delay or 0)*.001, g[29:49]))
    expected.append((struct.unpack('<2I', bytes(u.mem_read(0x7824d0, 4))+bytes(u.mem_read(0x780ea0, 4))), rows, seed))
out = subprocess.run([probe, 'pane'], input=b''.join(panes), capture_output=True, check=True).stdout; at = pieces = 0
for index, (dims, rows, last) in enumerate(expected):
    status, n0, n1, count = struct.unpack_from('<iIII', out, at); at += 16
    assert status == 0 and (n0, n1) == dims and count == len(rows), (index, status, n0, n1, count, dims, len(rows))
    for row in rows:
        got = struct.unpack_from('<20fif20f', out, at); at += 42*4; pieces += 1
        assert got[20] == row[1] and close(got[21], row[2]), (index, got[20:22], row[1:3])
        for field, (x, y) in enumerate(zip(got[:20]+got[22:], row[0]+row[3])):
            worst = max(worst, abs(x-y)); assert close(x, y, 60), (index, field, x, y)
    assert struct.unpack_from('<I', out, at)[0] == last, index; at += 4
assert at == len(out)
# Blast falloff against one listed pane.
u.mem_write(world+0xa8, w(1, 1, data+0x7000)); u.mem_write(data+0x7000, w(room)); broken = []; blasts = []; wanted = []
u.mem_write(room+0x28, w(face)); u.mem_write(0x782734, w(0, 0))
for case in range(4096):
    lo = [rng.uniform(-4, 4) for _ in range(3)]; hi = [x+rng.uniform(.01, 4) for x in lo]; c = [rng.uniform(-6, 6) for _ in range(3)]
    radius, damage, life = rng.uniform(.2, 8), rng.uniform(0, 300), rng.uniform(.1, 200)
    lo, hi, c = ([f32(x) for x in p] for p in (lo, hi, c)); radius, damage, life = map(f32, (radius, damage, life))
    blasts.append(f(life, *lo, *hi, *c, radius, damage)); u.mem_write(room+8, f(*lo, *hi)); u.mem_write(room+0x94, f(life)+bytes(4))
    u.mem_write(data+0x6000, f(*c)+f(*(x-radius for x in c))+f(*(x+radius for x in c))); broken.clear()
    call(0x491f50, w(data+0x6000, data+0x600c, data+0x6018)+f(damage, radius))
    wanted.append((struct.unpack('<f', u.mem_read(room+0x94, 4))[0], len(broken)))
out = subprocess.run([probe, 'blast'], input=b''.join(blasts), capture_output=True, check=True).stdout
for index, (life, count) in enumerate(wanted):
    got = struct.unpack_from('<fI', out, index*8); assert got[1] == count and abs(got[0]-life) <= 2e-5*max(1, abs(life)), (index, got, life, count)
# Contact response of one moving piece; the world query supplies the contact.
contacts = []; wanted = []; settled = 0
u.mem_write(0x5a4014, f(f32(1/60))); u.mem_write(0x5a00dc, f(f32(9.8))); u.mem_write(face+0x44, w(0))
for case in range(4096):
    n = [0.0, 1.0, 0.0] if case % 3 == 0 else unit([rng.gauss(0, 1), rng.gauss(0, 1)+case % 2*2, rng.gauss(0, 1)])
    n = [f32(x) for x in n]; vel = [f32(rng.uniform(-9, 9)) for _ in range(3)]; p = [f32(rng.uniform(-9, 9)) for _ in range(3)]
    if sum(x*y for x, y in zip(n, vel)) > 0: vel = [-x for x in vel]
    bounces, seed0 = rng.randrange(1, 5), rng.getrandbits(32)
    contacts.append(f(*vel, *p, *n, f32(1/60), f32(9.8))+w(bounces, seed0))
    u.mem_write(pool, bytes(0xc8)); u.mem_write(pool+0x40, f(*vel)); u.mem_write(pool+0x60, w(bounces, 0, room))
    u.mem_write(face, f(*n)); hit = p; seed = seed0; call(0x491490, w(pool))
    g = struct.unpack('<50f', u.mem_read(pool, 0xc8)); k = struct.unpack('<50i', u.mem_read(pool, 0xc8))
    done = n[1] >= f32(.7) and k[24] <= 0; settled += done; wanted.append((g, k[24], done, seed))
out = subprocess.run([probe, 'contact'], input=b''.join(contacts), capture_output=True, check=True).stdout
for index, (g, bounces, done, last) in enumerate(wanted):
    got = struct.unpack_from('<20fif20fII', out, index*176)
    assert got[20] == bounces and got[42] == done and got[43] == last, (index, got[20], bounces, got[42:], done, last)
    pairs = zip(got[:12], g[2:14]) if done else zip(got[12:19], g[16:23])
    for x, y in pairs: assert close(x, y, 10), (index, done, x, y)
report = dict(result='PASS', panes=len(panes), pieces=pieces, worst_piece_difference=worst, blasts=len(blasts), contacts=len(contacts), settled=settled,
    scope='Original 492530/492e30/492fd0/4920f0 (rectangular panes, one room), 491f50 falloff and 491490 contact response with the '
          'world query, timers and CRT generator supplied. The non-rectangular builder 4930b0, sounds, drawing and room lists are not covered.')
(root/'artifacts').mkdir(exist_ok=True); (root/'artifacts/glass.json').write_text(json.dumps(report, indent=2)+'\n'); print(report)
