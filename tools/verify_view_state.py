"""Compare the states of the player's own weapon with RF.exe 4aa230, 4aa3a0 and 4aa560."""
import hashlib, random, struct, subprocess, sys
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
stack, player, entity, mode, WEAPON = data+0xf0000, data+0x1000, data+0x4000, data+0x8000, 5
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
f = lambda *v: struct.pack('<%df' % len(v), *v)
firing, weights = 0, [0, 0, 0]
def hook(m, address, size, context):
    global weights
    esp = m.reg_read(UC_X86_REG_ESP); a = struct.unpack('<4I', m.mem_read(esp, 16)); value = 0
    if address == 0x426fc0: value = entity
    elif address == 0x4ae0d0: value = 0x1234
    elif address == 0x4a5910: value = WEAPON
    elif address == 0x41a830: value = firing
    elif address == 0x4c85b0: value = next(i for i in range(3) if names[i] == a[2])
    elif address == 0x5033f0: weights = [0, 0, 0]
    elif address == 0x503390: weights[a[2]-100] = struct.unpack('<f', w(a[3]))[0]
    m.reg_write(UC_X86_REG_EAX, value); m.reg_write(UC_X86_REG_ESP, esp+4); m.reg_write(UC_X86_REG_EIP, a[0])
names = struct.unpack('<3I', u.mem_read(0x5a0af4, 12))
for a in (0x426fc0, 0x4ae0d0, 0x4a5910, 0x41a830, 0x4c85b0, 0x4a9fd0, 0x429990, 0x5033f0, 0x503390): u.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
u.mem_write(0x7c75d4, w(player)); u.mem_write(entity+0x858, w(mode)); u.mem_write(player+0x34, w(0x1234))
rng = random.Random(0x4aa3a0); commands, expected = [], []; info = 0x85cd08+WEAPON*0x550
for run in range(60):
    clips = rng.choice((1, 3, 7, 5)); fresh = 1; u.mem_write(player+0x10d8, f(0, 0)+w(0, -1)); dt = rng.choice((1/60, 1/30, .011, .05))
    for i in range(3): u.mem_write(info+0x2b0+i*28, w(100+i if clips >> i & 1 else -1))
    for step in range(200):
        if step % 25 == 0:
            firing = int(rng.random() < .25); kind = rng.choice((1, 1, 1, 1, 4, 7, 3)); fast = int(rng.random() < .8); low = int(rng.random() < .2)
            command = rng.choice(((0, 0, 0), (0, 0, 1), (1, 0, 0), (-.5, 0, -.5), (.05, 0, .05), (0, 1, 0))); speed = rng.choice((0, .1, .3, 6.))
        dt32 = struct.unpack('<f', f(dt))[0]; u.mem_write(0x5a4014, f(dt))
        u.mem_write(mode+4, w(kind)); u.mem_write(entity+0x8c4, w(fast)); u.mem_write(entity+0x810, w(0x400*low))
        u.mem_write(entity+0x714, f(*command)); u.mem_write(entity+0x144, f(speed, 0, 0))
        u.mem_write(stack, w(stop, player, WEAPON)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
        u.emu_start(0x4aa230, stop, count=100000); assert u.reg_read(UC_X86_REG_EIP) == stop
        duration, elapsed = struct.unpack('<2f', u.mem_read(player+0x10d8, 8)); current, following = struct.unpack('<2i', u.mem_read(player+0x10e0, 8))
        commands.append(w(fresh, clips, firing, int(kind == 1 and fast or low))+f(*command, dt)); fresh = 0
        expected.append((current, following, duration, elapsed, *weights))
out = subprocess.check_output([str(root/'build/pc/Release/rf_view_state_probe.exe')], input=b''.join(commands))
assert len(out) == 28*len(expected); blends = 0
for n, want in enumerate(expected):
    got = struct.unpack_from('<2i5f', out, n*28); blends += want[2] > 0
    timed = got[2] > 0 or want[2] > 0
    assert got[:3] == want[:3] and (not timed or got[3] == want[3]) and max(abs(x-y) for x, y in zip(got[4:], want[4:])) < 2e-7, (n, got, want, commands[n].hex())
print(dict(result='PASS', steps=len(expected), blending=blends))
