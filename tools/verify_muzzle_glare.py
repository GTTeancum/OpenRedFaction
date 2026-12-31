"""Compare the third-person muzzle flash with RF.exe 414520."""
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
probe = str(root/'build/pc/Release/rf_muzzle_glare_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(data, 0x100000); u.mem_map(stop, 4096)
stack = data+0xf0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
colors = []; draws = {}
def arg(n, kind='I'): return struct.unpack('<'+kind, u.mem_read(u.reg_read(UC_X86_REG_ESP)+4*n, 4))[0]
def vec(p): return struct.unpack('<3f', u.mem_read(p, 12))
def hook(m, address, size, context):
    if address == 0x40d760: m.mem_write(arg(1), f(*camera)); m.reg_write(UC_X86_REG_EAX, arg(1))
    elif address == 0x40d780: m.mem_write(arg(1), f(*view)); m.reg_write(UC_X86_REG_EAX, arg(1))
    elif address == 0x50cf80: colors.append(arg(4))
    elif address == 0x515c00: draws['beam'] = vec(arg(1)), vec(arg(2)), arg(3, 'f')
    elif address == 0x515b40: draws['corona'] = vec(arg(1)), arg(2, 'f'), arg(3, 'f'), arg(4)
    esp = m.reg_read(UC_X86_REG_ESP); back, = struct.unpack('<I', m.mem_read(esp, 4))
    m.reg_write(UC_X86_REG_ESP, esp+4); m.reg_write(UC_X86_REG_EIP, back)
for a in (0x40d760, 0x40d780, 0x50cf80, 0x50d060, 0x515c00, 0x515b40): u.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
rng = random.Random(0x414520); f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]
def unit(): v = [rng.gauss(0, 1) for _ in range(3)]; n = math.sqrt(sum(x*x for x in v)); return [f32(x/n) for x in v]
info, player = 0x5c9e98, data+0x2000
u.mem_write(0x7c763c, w(player)); u.mem_write(player, bytes(0x100)); u.mem_write(0x59613c, f(90))
cases = []; expected = []
for case in range(6000):
    cone, intensity, radius, length = f32(rng.uniform(0, 80)), f32(rng.uniform(0, 2)), f32(rng.uniform(.05, 3)), f32(rng.uniform(.1, 4))
    camera = [f32(rng.uniform(-80, 80)) for _ in range(3)]; view = [0.0]*9; view[6:9] = [f32(x*.999999) for x in unit()]
    direction = unit(); toward = unit() if case % 3 else view[6:9]; reach = 10**rng.uniform(-.5, 2)
    position = [f32(camera[k]+toward[k]*reach+rng.uniform(-.1, .1)) for k in range(3)]
    if case % 5 == 0:                             # looking nearly down the barrel
        direction = [-x+rng.uniform(-.02, .02) for x in toward]; n = math.sqrt(sum(x*x for x in direction)); direction = [f32(x/n*.999999) for x in direction]
    u.mem_write(info, bytes(0x34)); u.mem_write(info+0xc, w(5)+f(cone, intensity, radius, 0, 0)+w(6)+f(.25, length))
    u.mem_write(data+0x3000, f(*position)); u.mem_write(data+0x3010, f(*[0]*6, *direction))
    colors.clear(); draws.clear()
    u.mem_write(stack, w(stop, 0, data+0x3000, data+0x3010, 0)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(0x414520, stop, count=2000000); assert u.reg_read(UC_X86_REG_EIP) == stop
    assert draws['beam'][1] == tuple(position) and draws['beam'][2] == .25 and draws['corona'][0] == tuple(position) and draws['corona'][1] == 0
    assert draws['corona'][3] == 0x06110c41
    cases.append(f(cone, intensity, radius, length, *position, *direction, *camera, *view[6:9], 90)); expected.append((draws['beam'][0], draws['corona'][2], colors[0], colors[1]))
out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout
assert len(out) == 24*len(cases); worst = 0.0; steps = 0
for i, (end, radius, beam, corona) in enumerate(expected):
    r = struct.unpack_from('<4f2I', out, 24*i)
    for a, b in zip(r[:4], (*end, radius)):
        worst = max(worst, abs(a-b)); assert abs(a-b) <= 2e-5*max(1, abs(b)), (i, a, b)
    # A byte may differ by one where the scaled value sits on a whole number.
    assert abs(r[4]-beam) <= 1 and abs(r[5]-corona) <= 1, (i, r[4:], beam, corona); steps += (r[4] != beam)+(r[5] != corona)
assert steps < len(cases)//100, steps
print('PASS muzzle glare: %d flashes equal RF.exe 414520, worst length difference %.3g, %d alpha bytes one step apart' % (len(cases), worst, steps))
