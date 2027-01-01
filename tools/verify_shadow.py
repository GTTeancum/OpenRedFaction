"""Compare the shadow under people with RF.exe 4caac0 (its shape) and 4ca670 (one face)."""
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
probe = str(root/'build/pc/Release/rf_shadow_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(0, 0x1000); u.mem_map(data, 0x200000); u.mem_map(stop, 4096); stack = data+0x1f0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
rd = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
rf = lambda a, n: struct.unpack('<%df' % n, u.mem_read(a, 4*n))
args, shape, faces, edges, points = data, data+0x1000, data+0x2000, data+0x3000, data+0x5000
got = {}
def back(m, pop=0, eax=None):
    esp = m.reg_read(UC_X86_REG_ESP)
    if eax is not None: m.reg_write(UC_X86_REG_EAX, eax)
    m.reg_write(UC_X86_REG_ESP, esp+4+pop); m.reg_write(UC_X86_REG_EIP, rd(esp))
def hook(m, address, size, context):
    esp = m.reg_read(UC_X86_REG_ESP)
    if address == 0x503230:                       # model, place, turn, root bone
        m.mem_write(rd(esp+8), f(*got['root'])); back(m, 0, 1)
    elif address == 0x4ca9f0:                     # the first walk of a solid has the shape
        got['shape'] = bytes(m.mem_read(rd(esp+12), 0x114)); m.reg_write(UC_X86_REG_EIP, stop)
    elif address == 0x40a490: back(m, 0, faces)
    elif address == 0x494a60: back(m, 4, 0)       # no more faces
    elif address == 0x4ca470:
        n = rd(esp+4); got['n'] = n; got['out'] = rf(rd(esp+8), 3*n); got['uv'] = rf(rd(esp+12), 3*n); back(m)
for a in (0x503230, 0x4ca9f0, 0x40a490, 0x494a60, 0x4ca470): u.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
def call(address, *a):
    u.mem_write(stack, w(stop)+b''.join(x if isinstance(x, bytes) else w(x) for x in a))
    u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(address, stop, count=4000000); assert u.reg_read(UC_X86_REG_EIP) == stop
rng = random.Random(0x4caac0); f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]
def norm(v): n = math.sqrt(sum(x*x for x in v)); return [x/n for x in v]
def cross(a, b): return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]
cases, expect = [], []; drawn = 0
for case in range(4000):
    radius, alpha = f32(rng.uniform(.3, 2)), f32(rng.uniform(0, 1)); pos = [f32(rng.uniform(-60, 60)) for _ in range(3)]
    forward = norm([rng.gauss(0, 1), 0 if case % 5 else rng.gauss(0, .5), rng.gauss(0, 1)]); right = norm(cross([0, 1, 0], forward)); up = cross(forward, right)
    if case % 7 == 0: a = rng.uniform(0, 6.3); right, up = [math.cos(a)*right[k]+math.sin(a)*up[k] for k in range(3)], [math.cos(a)*up[k]-math.sin(a)*right[k] for k in range(3)]
    orient = [f32(x) for x in right+up+forward]; got['root'] = [f32(rng.gauss(0, .2)) for _ in range(3)]
    center = [f32(pos[k]+f32(sum(got['root'][i]*orient[i*3+k] for i in range(3)))) for k in range(3)]
    u.mem_write(args, f(radius)+w(1, 0)+f(*pos, *orient)); u.mem_write(0x873860, w(0))
    call(0x4caac0, 0, args, f(alpha), 0); s = got['shape']
    shape_words = struct.unpack('<69f', s[:276])
    # a face below, sometimes small, steep or of a kind that takes none
    normal = norm([rng.gauss(0, .25), 1, rng.gauss(0, .25)]) if case % 6 else norm([rng.gauss(0, 1), rng.uniform(-.2, .3), rng.gauss(0, 1)])
    side = norm(cross(normal, [rng.gauss(0, 1) for _ in range(3)])); other = cross(normal, side); n = rng.randint(3, 9)
    at = [center[0]+rng.gauss(0, radius), center[1]-rng.uniform(-.3, 2.8)*radius, center[2]+rng.gauss(0, radius)]; size = rng.uniform(.2, 6)
    turn = rng.uniform(0, 6); pts = []
    for k in range(n): a = turn-2*math.pi*k/n; pts.append([f32(at[i]+size*(math.cos(a)*side[i]+math.sin(a)*other[i])) for i in range(3)])
    flags = rng.choice([0]*9+[4, 0x40, 8, 1]); portal = rng.choice([0]*12+[3, -1])
    u.mem_write(shape, s); u.mem_write(faces, f(*normal, 0)+bytes(0x18)+w(flags, 0, 0)+struct.pack('<hh', portal, 0)+bytes(8)+w(edges)+bytes(0x40))
    for k, q in enumerate(pts): u.mem_write(points+k*0x40, f(*q)); u.mem_write(edges+k*0x20, w(points+k*0x40, 0, 0, 0, 0, edges+(k+1)%n*0x20, 0, 0))
    got['n'] = 0; call(0x4ca670, 0, shape, faces+0x200, 0, 0); m = got['n']; drawn += m > 0
    cases.append(f(*center, *orient[:3], radius, alpha, normal[1])+w(flags, portal, n)+b''.join(f(*q) for q in pts))
    expect.append((shape_words, m, got.get('out', ())[:3*m] if m else (), got['uv'] if m else ()))
blob = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout; at = 0; worst = 0
def near(a, b, tol, what):
    global worst
    for x, y in zip(a, b): worst = max(worst, abs(x-y)/max(1, abs(y))); assert abs(x-y) <= tol*max(1, abs(y)), (what, a, b)
skipped = 0
for case, (s, m, out, uv) in enumerate(expect):
    got_planes = struct.unpack_from('<24f', blob, at); light = struct.unpack_from('<3f', blob, at+96); tan, size = struct.unpack_from('<2f', blob, at+108)
    box = struct.unpack_from('<6f', blob, at+116); n, = struct.unpack_from('<I', blob, at+140); at += 144
    points_ = struct.unpack_from('<%df' % (3*n), blob, at); at += 12*n; uvs = struct.unpack_from('<%df' % (2*n), blob, at); at += 8*n
    near(got_planes, s[:24], 2e-5, ('planes', case)); near(light, s[24:27], 1e-6, 'light'); near((tan, size), s[65:67], 2e-6, 'cone'); near(box, s[57:63], 1e-5, ('box', case))
    if n != m:                                    # a corner within rounding of a plane
        skipped += 1; continue
    near(points_, out, 2e-4, ('points', case)); near(uvs, [x for i, x in enumerate(uv) if i % 3 < 2], 2e-4, ('uv', case))
assert skipped <= 4, skipped
print('shadow PASS: 4000 shapes, %d faces shaded, %d differ in rounding at a corner, worst %.2g' % (drawn, skipped, worst))
