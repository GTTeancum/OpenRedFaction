"""Compare surface marks with RF.exe 4d5440 (limits aside), 4d5da0, 4d6240 and 4d67d0."""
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
probe = str(root/'build/pc/Release/rf_decal_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(0, 0x1000); u.mem_map(data, 0x200000); u.mem_map(stop, 4096); stack = data+0x1f0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
rd = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
rf = lambda a, n: struct.unpack('<%df' % n, u.mem_read(a, 4*n))
state = {'turn': (0, 0, 1), 'poly': 0}
heap = data+0x100000
def ret(m, pop=0):
    esp = m.reg_read(UC_X86_REG_ESP); back = rd(esp)
    m.reg_write(UC_X86_REG_ESP, esp+4+pop); m.reg_write(UC_X86_REG_EIP, back)
def hook(m, address, size, context):
    if address == 0x4fad10: m.mem_write(m.reg_read(UC_X86_REG_ECX), f(*state['turn'])); ret(m)
    elif address == 0x4d7ec0:                     # polygon pool
        m.reg_write(UC_X86_REG_EAX, heap+state['poly']*0x540); state['poly'] += 1; ret(m)
    elif address == 0x573619:                     # operator new, for the two scratch lists
        m.reg_write(UC_X86_REG_EAX, state['new']); state['new'] += 0x2000; ret(m)
    elif address == 0x57360e: ret(m)              # operator delete
for a in (0x4fad10, 0x4d7ec0, 0x573619, 0x57360e): u.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
def call(address, *args):
    u.mem_write(stack, w(stop)+b''.join(a if isinstance(a, bytes) else w(a) for a in args))
    u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(address, stop, count=4000000); assert u.reg_read(UC_X86_REG_EIP) == stop
    return u.reg_read(UC_X86_REG_EAX)
rng = random.Random(0x4d5440); f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]
def norm(v): n = math.sqrt(sum(x*x for x in v)); return [x/n for x in v]
def unit(): return norm([rng.gauss(0, 1) for _ in range(3)])
def cross(a, b): return [a[1]*b[2]-a[2]*b[1], a[2]*b[0]-a[0]*b[2], a[0]*b[1]-a[1]*b[0]]
def dot(a, b): return sum(x*y for x, y in zip(a, b))
def face(center, normal, size, level):
    side = norm(cross(normal, unit())); up = cross(normal, side); n = rng.randint(3, 8); turn = rng.uniform(0, 6)
    pts = []
    for k in range(n):
        a = turn+2*math.pi*k/n; r = size*rng.uniform(.8, 1.0) if n < 5 else size
        pts.append([f32(center[i]+r*(math.cos(a)*side[i]+math.sin(a)*up[i])) for i in range(3)])
    normal = [f32(x) for x in normal]; plane = normal+[f32(-dot(normal, pts[0]))]
    lo = [f32(min(p[i] for p in pts)-.0001) for i in range(3)]; hi = [f32(max(p[i] for p in pts)+.0001) for i in range(3)]
    flags = rng.choice([0]*12+[4 if level else 0, 0x80, 0x2000, 0x20, 0x40, 8, 0x10]); portal = rng.choice([0]*15+[2])
    return plane, lo, hi, flags, portal, pts
solid, faces_at, verts_at = data+0x1000, data+0x4000, data+0x8000
def original(kind, pos, basis, extent, tiling, flags, turn, faces):
    state.update(turn=turn, poly=0, new=data+0x20000)
    u.mem_write(0x9bb6f0, bytes(12)); u.mem_write(0x9c2f00, bytes(12)); u.mem_write(0xc4d568, bytes(0x1c))
    call(0x4d4f40); u.mem_write(solid, bytes(0x400)); u.mem_write(solid+0x70, w(faces_at)); at = verts_at
    for i, (plane, lo, hi, ff, portal, pts) in enumerate(faces):
        p = faces_at+i*0x60; loop = at+0x400
        u.mem_write(p, f(*plane, *lo, *hi)+w(ff, 0, 0)+struct.pack('<hhi', portal, -1, i)+w(0, loop, 0, 0, 0, 0, p+0x60 if i+1 < len(faces) else 0)+bytes(12))
        u.mem_write(p+0x54, w(p+0x60 if i+1 < len(faces) else 0))
        for k, q in enumerate(pts):
            u.mem_write(at+k*0x2c, f(*q)); u.mem_write(loop+k*0x20, w(at+k*0x2c, 0, 0, 0, 0, loop+(k+1)%len(pts)*0x20, loop+(k-1)%len(pts)*0x20))
        at += 0x800
    u.mem_write(data, f(*pos)+f(*basis)+f(*extent))
    d = call(0x4d5440, solid, 0, 0, data, data+0xc, data+0x30, 1, 255, flags, -1, f(tiling))
    assert d; polys = {}; head = p = rd(d+0xd4)
    while p:
        n = rd(p+0xd0); i = (rd(p+0x520)-faces_at)//0x60
        polys[i] = ([rf(p+0xd4+0x2c*k+0x10, 3) for k in range(n)], [rf(p+0xd4+0x2c*k, 2) for k in range(n)], [rf(p+8*k, 2) for k in range(25)])
        p = rd(p+0x528)
        if p == head: break
    return polys, rf(d+0xc, 9), rf(d+0x5c, 24), rf(d+0xbc, 6)
def pack(pos, basis, extent, tiling, flags): return f(*pos, *basis, *extent, tiling)+w(flags)
def packface(fc):
    plane, lo, hi, ff, portal, pts = fc
    return f(*plane, *lo, *hi)+w(ff, portal, len(pts))+b''.join(f(*p) for p in pts)+bytes(12*(8-len(pts)))
def run(cases): return subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout
worst = 0.0
def close(a, b, what, tol=2e-4):
    global worst
    for x, y in zip(a, b): worst = max(worst, abs(x-y)); assert abs(x-y) <= tol*max(1, abs(y)), (what, a, b)
marks, placed, tiles, polys_total = 0, 0, 0, 0
first, second = [], []; expect = []
for case in range(2500):
    base = [rng.uniform(-40, 40) for _ in range(3)]; normal = unit() if case % 4 else rng.choice([[0, 1, 0], [0, -1, 0], [1, 0, 0], [0, 0, -1]])
    level = case % 3 == 0; extent = [f32(rng.uniform(.05, 3)) for _ in range(3)]
    if not level: extent = [extent[0]*.3]*3
    pos = [f32(base[i]+normal[i]*.001) for i in range(3)]; faces = [face(base, normal, rng.uniform(.1, 4), level)]
    for _ in range(rng.randint(0, 3)):
        n = norm([normal[i]*rng.uniform(-.2, 1)+unit()[i] for i in range(3)]); faces.append(face([base[i]+rng.gauss(0, .4)*max(extent) for i in range(3)], n, rng.uniform(.1, 4), level))
    while len(faces) < 4: faces.append(face([500, 500, 500], unit(), 1, level))
    turn = [f32(x) for x in unit()]; tiling = f32(rng.uniform(.3, 3))
    if level:
        flags = 0xb | rng.choice([0, 0, 0x20, 0x40, 0x80]); inward = norm([-x+rng.gauss(0, .1) for x in normal])
        right = norm(cross(unit(), inward)); basis = right+cross(inward, right)+inward
    else:
        flags = 0x100 | (4 if case % 2 else 0); out = [f32(x) for x in normal]
        right = norm(cross(unit(), out)); basis = right+cross(out, right)+out
    basis = [f32(x) for x in basis]
    polys, obasis, planes, bounds = original(0, pos, basis, extent, tiling, flags, turn, faces)
    first.append(w(1)+pack(pos, basis, extent, tiling, flags)+f(*turn)+b''.join(packface(x) for x in faces) if not level else b'')
    expect.append((level, pos, basis, extent, tiling, flags, faces, polys, obasis, planes, bounds))
out = run(first); at = 0; chosen = []
for level, pos, basis, extent, tiling, flags, faces, polys, obasis, planes, bounds in expect:
    if not level:
        r = struct.unpack_from('<39f', out, at); at += 156; placed += 1
        close(r[:9], obasis, 'basis'); close(r[9:33], planes, 'planes'); close(r[33:36], bounds[:3], 'low'); close(r[36:], bounds[3:], 'high')
        basis = r[:9]
    chosen.append(basis)
    for fc in faces: second.append(w(0)+pack(pos, basis, extent, tiling, flags)+packface(fc))
assert at == len(out)
out = run(second); at = 0; skipped = 0
for (level, pos, basis, extent, tiling, flags, faces, polys, obasis, planes, bounds) in expect:
    for i, fc in enumerate(faces):
        n = struct.unpack_from('<I', out, at)[0]; pts = struct.unpack_from('<75f', out, at+4); uv = struct.unpack_from('<50f', out, at+304); at += 504
        if i not in polys:
            # An unoriented mark only lands on the faces that oriented it (4d6910).
            assert not n or not level, (i, n, fc, extent); skipped += bool(n); continue
        opts, ouv, oface = polys[i]
        assert n if level else n == len(opts), (n, len(opts), pts[:3*n], opts) # authored marks keep the whole face
        polys_total += 1
        for k in range(0 if level else n): close(pts[3*k:3*k+3], opts[k], 'point')
        if level:
            for k in range(len(fc[5])): close(uv[2*k:2*k+2], oface[k], 'tile', 1e-3)
            tiles += bool(flags & 0xc0)
        else:
            for k in range(n): close(uv[2*k:2*k+2], ouv[k], 'uv', 2e-3)
assert at == len(out) and polys_total > 2000 and tiles > 100
print('PASS decals: %d marks on %d faces equal RF.exe 4d5440 (%d oriented from their surroundings, %d tiled), worst difference %.3g' % (len(expect), polys_total, placed, tiles, worst))
