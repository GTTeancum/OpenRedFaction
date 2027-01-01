"""Compare who an emitter's particles burn, and how much, with RF.exe 495120 and 494d40."""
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
probe = str(root/'build/pc/Release/rf_particle_burn_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(0, 0x1000); u.mem_map(data, 0x200000); u.mem_map(stop, 4096); stack = data+0x1f0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
rd = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
rf = lambda a, n: struct.unpack('<%df' % n, u.mem_read(a, 4*n))
head, parts, people = data+0x100, data+0x1000, data+0x8000; log = []
def back(m, eax=0): esp = m.reg_read(UC_X86_REG_ESP); m.reg_write(UC_X86_REG_EAX, eax & 0xffffffff); m.reg_write(UC_X86_REG_EIP, rd(esp)); m.reg_write(UC_X86_REG_ESP, esp+4)
def arg(m, i): return rd(m.reg_read(UC_X86_REG_ESP)+4+4*i)
def shield(m): back(m, 1 if arg(m, 0) else 0)
def hurt(m):
    assert arg(m, 3) == 0xffffffff; log.append((current(), arg(m, 0), rf(m.reg_read(UC_X86_REG_ESP)+8, 1)[0], arg(m, 2), arg(m, 4)))
    m.mem_write(data+0x80, f(0)); m.reg_write(UC_X86_REG_EIP, data+0x10)
def current(): return (u.reg_read(UC_X86_REG_ESI)-parts)//0x78
def room(m): back(m, rd(m.reg_read(UC_X86_REG_ECX)))
from unicorn.x86_const import UC_X86_REG_ESI, UC_X86_REG_ECX
u.mem_write(data+0x10, bytes([0xd9, 0xee, 0xc3])) # fldz; ret
hooks = {0x4892c0: hurt, 0x410c70: shield, 0x40a0e0: back, 0x45d630: back, 0x42cca0: back, 0x42a8e0: back, 0x40a490: room, 0x427020: lambda m: back(m, rd(arg(m, 0)+0x810) & 1)}
for at in hooks: u.hook_add(UC_HOOK_CODE, lambda m, a, s, c: hooks[a](m), begin=at, end=at)
u.mem_write(0x85cce4, w(9)); rng = random.Random(0x495120); f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]; cases, expect = [], []
v = lambda n, r: [f32(rng.uniform(-r, r)) for _ in range(n)]
for case in range(3000):
    count, near, seconds = rng.randrange(1, 41), rng.randrange(1, 5), f32(rng.uniform(.005, .05)); u.mem_write(head, w(parts, parts+0x78*(count-1))); before = []
    for i in range(count):
        life = f32(rng.uniform(.3, 2)); secondary = rng.choice([1, 1, 1, 9, 9, 3, 0, 8])|rng.randrange(16)<<12; p = bytearray(0x78)
        p[0:12] = w(parts+0x78*(i+1) if i+1 < count else head, parts+0x78*(i-1) if i else head, rng.choice([1, 2, 3, 4, 77])); p[12:0x28] = f(*v(3, 2), *v(3, 6), f32(rng.uniform(0, life*1.02)))
        p[0x34:0x48] = f(life, f32(rng.uniform(.05, 1.5)), f32(rng.uniform(-1, 4)), 0, 0); p[0x4c:0x50] = struct.pack('<HH', 1, secondary); p[0x58:0x5c] = w(1); u.mem_write(parts+0x78*i, bytes(p)); before.append(p)
    who = []
    for k in range(near):
        t = dict(handle=k+1, material=rng.choice([3, 3, 3, 3, 2]), flags=rng.choice([0, 0, 0, 0, 0, 4, 0x4000]), dead=rng.random() < .1, room=rng.random() < .95, weapon=rng.choice([9, 2]), broken=rng.random() < .3, at=v(3, 2), radius=f32(rng.uniform(.3, 1.2)), armor=f32(rng.choice([0, 3, 5, 40])), forward=v(3, 1)); who.append(t)
        o = people+0x1800*k; u.mem_write(o, bytes(0x1800)); u.mem_write(o+0x1c, b''); u.mem_write(o+0x2c, w(k+1)); u.mem_write(o+0x38, f(t['armor'], *t['at'])); u.mem_write(o+0x60, f(*t['forward'])); u.mem_write(o+0x7c, w(t['flags'])); u.mem_write(o+0x180, f(t['radius']))
        u.mem_write(o+0x1fc, w(t['material'])); u.mem_write(o+0x28c, w(people+0x1800*(k+1) if k+1 < near else 0x5cb060)); u.mem_write(o+0x294, w(data+0x200)); u.mem_write(o+0x2a4, w(t['weapon'])); u.mem_write(o+0x810, w(t['dead'])); u.mem_write(o+0x1450, w(not t['broken']))
        u.mem_write(o, w(data+0x400)); u.mem_write(data+0x400+0x160, bytes([1])); u.mem_write(o, w(data+0x400 if t['room'] else data+0x600))
    u.mem_write(0x7a3b08, w(0x7a3b08, 0x7a3b08)); u.mem_write(0x5cb2ec, w(people)); log.clear(); u.mem_write(stack, w(stop, head)+f(seconds)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(0x495120, stop, count=4000000); assert u.reg_read(UC_X86_REG_EIP) == stop; live = []
    for i in range(count):
        p = bytearray(u.mem_read(parts+0x78*i, 0x78))
        if not rd(parts+0x78*i+0x58): continue
        spent = p[0x4e] & 2 and not before[i][0x4e] & 2; p[0x4e:0x50] = before[i][0x4e:0x50]; live.append((i, bytes(p), spent))
    blob = b''.join(p for _, p, _ in live); assert len(blob) % 0x78 == 0
    cases.append(w(len(live), near)+blob.ljust(40*0x78, b'\0')+b''.join(w(t['handle'], t['material'], t['dead'] or t['flags'] != 0 or not t['room'], t['weapon'] == 9 and not t['broken'])+f(*t['at'], t['radius'], t['armor'], *t['forward']) for t in who).ljust(4*48, b'\0')); expect.append((live, list(log)))
out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout; assert len(out) == len(cases)*320, (len(out), len(cases)); tried = burned = 0
for n, (live, hits) in enumerate(expect):
    got = struct.unpack_from('<40I40f', out, n*320)
    for k, (i, p, spent) in enumerate(live):
        mine = {b+1 for b in range(4) if got[k] >> b & 1}; want = [h for h in hits if h[0] == i]; tried += got[k] >> 8; burned += len(want)
        assert mine == {h[1] for h in want} and bool(spent) == bool(want), (n, k, mine, want)
        for h in want: assert struct.pack('<f', h[2]) == struct.pack('<f', got[40+k]) and h[4] == (4 if p[0x4e] & 8 else 0xffffffff) and h[3] == struct.unpack_from('<I', p, 8)[0], (n, k, h, got[40+k])
print('particle burn PASS: 3000 updates, %d particles tried, %d burns' % (tried, burned))
