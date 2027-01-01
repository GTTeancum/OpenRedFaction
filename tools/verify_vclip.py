"""Compare a vclip's particle burst with RF.exe 4c16e0 and a bullet's bubbles with 4c9320, up to their requests to 496840."""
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
stack, thread, room, spot = data+0xf0000, data+0x1000, data+0x2000, data+0x3000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
made = []
def hook(m, address, size, context):
    esp = m.reg_read(UC_X86_REG_ESP); back, a, spawn = struct.unpack('<3I', m.mem_read(esp, 12)); value = 0
    if address == 0x577eef: value = thread
    elif address == 0x496840: made.append(bytes(m.mem_read(spawn, 28)+m.mem_read(spawn+0x28, 4)))
    elif address == 0x500290: value = 0                      # no vfx file
    m.reg_write(UC_X86_REG_EAX, value); m.reg_write(UC_X86_REG_ESP, esp+4); m.reg_write(UC_X86_REG_EIP, back)
hooks = [u.hook_add(UC_HOOK_CODE, hook, begin=a, end=a) for a in (0x577eef, 0x496840, 0x500290)]
rng = random.Random(0x4c16e0); commands, expected, births = [], [], 0
f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]
for case in range(1500):
    seed, count = rng.getrandbits(32), rng.randrange(1, 12); flags = 1 | rng.getrandbits(1) << 1; emitter = rng.getrandbits(1) << 3; directed = rng.getrandbits(1)
    vec = lambda s: [rng.uniform(-s, s) for _ in range(3)]
    offset, authored, position, direction = vec(1), vec(2), vec(100), vec(3)
    spread = rng.uniform(-1.2, 1.2); speeds = sorted(rng.uniform(0, 9) for _ in range(2)); lives = sorted(rng.uniform(.1, 4) for _ in range(2)); radii = sorted(rng.uniform(.01, 2) for _ in range(2))
    spawn, scale = rng.uniform(0, 2), rng.choice((1.0, .5, 2.0, rng.uniform(.1, 3)))
    clip = 0x858cb8
    u.mem_write(clip, bytes(0xe0)); u.mem_write(clip+0x14, w(-1)); u.mem_write(clip+0x2c, w(-1)); u.mem_write(clip+0x30, w(flags, count))
    u.mem_write(clip+0x3c, f(*offset, *authored, spread, *speeds)); u.mem_write(clip+0x68, f(spawn)+w(emitter)); u.mem_write(clip+0x70, f(*lives, *radii))
    u.mem_write(thread+0x14, w(seed)); u.mem_write(spot, f(*position, *direction)); made.clear()
    u.mem_write(stack, w(stop, 0, room, 0, spot)+f(scale)+w(-1, spot+12 if directed else 0, 0)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(0x4c16e0, stop, count=2000000); assert u.reg_read(UC_X86_REG_EIP) == stop
    births += len(made); expected.append((list(made), u.mem_read(thread+0x14, 4)))
    commands.append(w(seed, count, flags, emitter, directed)+f(*offset, *authored, spread, *speeds, spawn, *lives, *radii, *position, *direction, scale))
out = subprocess.check_output([str(root/'build/pc/Release/rf_vclip_probe.exe')], input=b''.join(commands)); at = 0; worst = 0
for n, (want, state) in enumerate(expected):
    count, = struct.unpack_from('<I', out, at); at += 4; assert count == len(want), ('births', n, count, len(want))
    for row in want:
        a, b = struct.unpack_from('<8f', out, at), struct.unpack('<8f', row); at += 32
        for x, y in zip(a, b): worst = max(worst, abs(x-y)/max(1, abs(y))); assert abs(x-y) <= 1e-6*max(1, abs(y)), (n, a, b)
    assert out[at:at+4] == state, n; at += 4
# 4c9320, for a round fired by something other than the player
u.mem_write(0x426fc0, b'\x33\xc0\xc3'); u.mem_write(0x4a3740, b'\x33\xc0\xc3')
def bubble(m, address, size, context):
    esp = m.reg_read(UC_X86_REG_ESP); back, a, spawn = struct.unpack('<3I', m.mem_read(esp, 12))
    row = bytes(m.mem_read(spawn, 0x40)); made.append(row[:0x2c]+row[0x30:0x40]); m.reg_write(UC_X86_REG_EAX, 0); m.reg_write(UC_X86_REG_ESP, esp+4); m.reg_write(UC_X86_REG_EIP, back)
for h in hooks: u.hook_del(h)
u.hook_add(UC_HOOK_CODE, bubble, begin=0x496840, end=0x496840); u.hook_add(UC_HOOK_CODE, hook, begin=0x577eef, end=0x577eef)
shot, commands, expected, trail = data+0x4000, [], [], 0
for case in range(1500):
    seed = rng.getrandbits(32); origin = vec(100); way = vec(1); near = rng.uniform(0, 30); far = rng.uniform(.01, 40)
    size = math.sqrt(sum(x*x for x in way)); start = [o+x/size*near for o, x in zip(origin, way)]; end = [o+x/size*far for o, x in zip(start, vec(1))]
    u.mem_write(shot, bytes(0x400)); mode = rng.randrange(3) # just in, still in, begun in water
    u.mem_write(shot+0x3c, f(*end)); u.mem_write(shot+0x308, f(*origin)); u.mem_write(shot+0x2fc, f(*start)); u.mem_write(shot+0x6c, f(*start))
    if mode == 2: start = origin
    u.mem_write(shot+0x2f8, w((4, 0x11, 1)[mode])); u.mem_write(thread+0x14, w(seed)); made.clear()
    u.mem_write(stack, w(stop, shot)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(0x4c9320, stop, count=2000000); assert u.reg_read(UC_X86_REG_EIP) == stop
    rows = made
    trail += len(rows); expected.append((list(rows), u.mem_read(thread+0x14, 4))); commands.append(w(seed)+f(*origin, *start, *end))
out = subprocess.check_output([str(root/'build/pc/Release/rf_vclip_probe.exe'), 'bubbles'], input=b''.join(commands)); at = 0
for n, (want, state) in enumerate(expected):
    count, = struct.unpack_from('<I', out, at); at += 4; assert count == len(want), ('bubbles', n, count, len(want))
    for row in want:
        a, b = struct.unpack_from('<11f4I', out, at), struct.unpack('<11f4I', row); at += 60
        assert a[11:] == b[11:], (n, a, b)
        for x, y in zip(a[:11], b): worst = max(worst, abs(x-y)/max(1, abs(y))); assert abs(x-y) <= 1e-6*max(1, abs(y)), (n, a, b)
    assert out[at:at+4] == state, n; at += 4
# 4c96f0, a gun fired under water
commands, expected = [], []
for case in range(300):
    seed = rng.getrandbits(32); at = vec(100); u.mem_write(shot, f(*at)); u.mem_write(thread+0x14, w(seed)); made.clear()
    u.mem_write(stack, w(stop, shot, 0)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(0x4c96f0, stop, count=2000000); assert u.reg_read(UC_X86_REG_EIP) == stop and len(made) == 30
    expected.append((list(made), u.mem_read(thread+0x14, 4))); commands.append(w(seed)+f(*at))
out = subprocess.check_output([str(root/'build/pc/Release/rf_vclip_probe.exe'), 'muzzle'], input=b''.join(commands)); at = 0
for n, (want, state) in enumerate(expected):
    for row in want:
        a, b = struct.unpack_from('<11f4I', out, at), struct.unpack('<11f4I', row); at += 60
        assert a[11:] == b[11:], (n, a, b)
        for x, y in zip(a[:11], b): worst = max(worst, abs(x-y)/max(1, abs(y))); assert abs(x-y) <= 1e-6*max(1, abs(y)), (n, a, b)
    assert out[at:at+4] == state, n; at += 4
print(dict(result='PASS', cases=1500, particles=births, trails=1500, bubbles=trail, barrels=len(expected), worst=worst))
