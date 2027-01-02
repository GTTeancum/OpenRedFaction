"""Compare how particles bounce, drift in push regions, fall into water and break up with RF.exe 495120, 495880, 495700 and 495d50."""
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
probe = str(root/'build/pc/Release/rf_particle_world_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(0, 0x1000); u.mem_map(data, 0x200000); u.mem_map(stop, 4096); stack = data+0x1f0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
rd = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
rf = lambda a, n: struct.unpack('<%df' % n, u.mem_read(a, 4*n))
nodes, region, head, free = data+0x1000, data+0x4000, 0x7a3b80, 0x7a3b08; state = {}
def back(m, eax=0): esp = m.reg_read(UC_X86_REG_ESP); m.reg_write(UC_X86_REG_EAX, eax & 0xffffffff); m.reg_write(UC_X86_REG_EIP, rd(esp)); m.reg_write(UC_X86_REG_ESP, esp+4)
def arg(m, i): return rd(m.reg_read(UC_X86_REG_ESP)+4+4*i)
def rand(m): state['seed'] = (state['seed']*0x343fd+0x269ec3) & 0xffffffff; back(m, state['seed'] >> 16 & 0x7fff)
def path(m):
    at = state['asked']; state['asked'] += 1
    if at > 1 or not state['hits'][at]: m.mem_write(arg(m, 3)+4, w(0)); return back(m, 0)
    m.mem_write(arg(m, 3), f(state['part'])+w(not at and state['liquid'] and rd(nodes+0x58) >> 10 & 1)+f(*state['normal'][at])); back(m, 1)
def splash(m): state['splash'].append((arg(m, 0), rf(arg(m, 3), 3), struct.unpack('<f', w(arg(m, 4)))[0], arg(m, 7) & 255)); back(m)
hooks = {0x57312d: rand, 0x495ea0: path, 0x4c16e0: splash, 0x45cd20: lambda m: back(m, region if state['windy'] else 0), 0x40a0e0: back}
for at in hooks: u.hook_add(UC_HOOK_CODE, lambda m, a, s, c: hooks[a](m), begin=at, end=at)
u.mem_write(0x7a3ae8, w(1)); u.mem_write(0x7a3af0, f(0, -9.8, 0)); u.mem_write(0x856850, w(50)); u.mem_write(0x8568b0, w(60)); rng = random.Random(0x495880); f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]
def norm(v): n = math.sqrt(sum(x*x for x in v)); return [f32(x/n) for x in v]
v = lambda n, r: [f32(rng.uniform(-r, r)) for _ in range(n)]; cases, expect = [], []
for case in range(6000):
    seconds, seed = f32(rng.uniform(.01, .05)), rng.getrandbits(32); hits = [rng.random() < .8, rng.random() < .3]; part = f32(rng.uniform(.01, .99))
    normal = [norm(rng.choice([v(3, 1), [0, 1, 0]])) for _ in range(2)]; windy = rng.random() < .5; speed = rng.choice([.5, 8])
    flags = 1 | rng.choice([0, 0x10, 0x10, 0x10, 0x10]) | rng.choice([0, 0, 0x400]) | rng.choice([0, 0, 0x800]) | rng.choice([0, 0x80]) | rng.choice([0, 0xf0000000]) | rng.choice([0, 0x8000]) | rng.randrange(256) << 16 | rng.choice([0, 8])
    p = bytearray(0x78); p[0:12] = w(head, head, 0xffffffff); p[12:0x28] = f(*v(3, 50), *v(3, speed), rng.uniform(0, .5)); p[0x28:0x34] = w(*[rng.getrandbits(32) for _ in range(3)]); p[0x34:0x48] = f(rng.uniform(1, 2), rng.uniform(.05, 1.2), rng.uniform(-.2, .2), 0, 9.8); p[0x48:0x50] = w(7, 1); p[0x58:0x68] = w(flags, 0, 0, 1)
    forward = norm(v(3, 1)); kind = rng.choice([0, 2, 0x10, 0x12]) | rng.choice([0, 0, rng.randrange(16)]) << 16; strength = f32(rng.uniform(0, 20)); center = [f32(x+y) for x, y in zip(struct.unpack_from('<3f', p, 12), v(3, 5))]; turned = [0]*6+forward
    state.update(seed=seed, hits=hits, part=part, normal=normal, liquid=rng.random() < .6, windy=windy, splash=[], asked=0)
    u.mem_write(nodes, bytes(p)); u.mem_write(head, w(nodes, nodes)); rest = [nodes+0x78*i for i in range(1, 6)]
    for i, at in enumerate(rest): u.mem_write(at, bytes(0x78)); u.mem_write(at, w(rest[i+1] if i < 4 else free, rest[i-1] if i else free))
    u.mem_write(free, w(rest[0], rest[-1])); u.mem_write(0x7a3b04, w(6)); u.mem_write(0x7a3bf8, w(1)); u.mem_write(region, w(1, 0, kind)+f(*center, *turned)); u.mem_write(region+0x64, f(strength))
    u.mem_write(stack, w(stop, head)+f(seconds)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f); u.emu_start(0x495120, stop, count=1000000); assert u.reg_read(UC_X86_REG_EIP) == stop; live, at = [], rd(head)
    while at != head: live.append(bytes(u.mem_read(at, 0x78))); at = rd(at)
    expect.append((state['seed'], list(state['splash']), live))
    cases.append(f(seconds)+w(seed, windy, *hits, state['liquid'])+f(part, *normal[0], *normal[1])+w(1, 0, kind)+f(*center, *turned, 1e12)+f(*[0]*9, strength)+w(1)+bytes(p))
out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout; size = 28+5*0x78; assert len(out) == size*len(cases), (len(out)/len(cases), size); worst = pieces = splashes = 0
for n, (seed, splash, live) in enumerate(expect):
    got = out[n*size:(n+1)*size]; status, mine, count, left = struct.unpack_from('<iIII', got); assert (status, mine, count, left) == (0, seed, len(splash), len(live)), (n, status, mine == seed, count, len(splash), left, len(live)); pieces += max(0, left-1); splashes += count
    for kind, at, scale, sound in splash: worst = max([worst]+[abs(x-y) for x, y in zip(struct.unpack_from('<3f', got, 16), at)]); assert sound == 0
    for i, p in enumerate(live):
        q = got[28+0x78*i:28+0x78*(i+1)]; assert q[0x58:0x5c] == p[0x58:0x5c] and q[0x28:0x30] == p[0x28:0x30], (n, i, q[0x58:0x5c].hex(), p[0x58:0x5c].hex())
        for a, b in ((0xc, 7), (0x34, 5)):
            for k, (x, y) in enumerate(zip(struct.unpack_from('<%df' % b, q, a), struct.unpack_from('<%df' % b, p, a))): worst = max(worst, abs(x-y)/max(1, abs(y))); assert abs(x-y) <= 1e-5*max(1, abs(y)), (n, i, hex(a+4*k), x, y)
print('particle world PASS: 6000 updates, %d pieces, %d splashes, worst %.1e' % (pieces, splashes, worst))
