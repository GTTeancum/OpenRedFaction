"""Compare whether a shot at the player only passes close by with RF.exe 4c8840."""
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
stack, thread, shooter, target, shot, info = data+0xf0000, data+0x1000, data+0x4000, data+0x8000, data+0xc000, data+0x10000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
played = []
def hook(m, address, size, context):
    esp = m.reg_read(UC_X86_REG_ESP); back, a = struct.unpack('<2I', m.mem_read(esp, 8)); value = 0
    if address == 0x577eef: value = thread
    elif address == 0x426fc0: value = shooter
    elif address == 0x434da0: value = a
    elif address == 0x5056a0: played.append(a)
    m.reg_write(UC_X86_REG_EAX, value); m.reg_write(UC_X86_REG_ESP, esp+4); m.reg_write(UC_X86_REG_EIP, back)
for a in (0x577eef, 0x426fc0, 0x4c91b0, 0x434da0, 0x5056a0): u.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
u.mem_write(shot+0x294, w(info)); u.mem_write(info+0xc0, f(300)); u.mem_write(info+0x1f0, w(77, 78))
rng = random.Random(0x4c8840); commands, expected, misses = [], [], 0
for case in range(8000):
    seed, steady, difficulty = rng.getrandbits(32), rng.random() < .1, rng.randrange(4)
    now = rng.randrange(20000, 900000); since = now-rng.choice((0, rng.randrange(0, 1500), rng.randrange(0, 9000)))
    at = [rng.uniform(-200, 200) for _ in range(3)]; near = rng.choice((.8, 3, 30)); far = rng.choice((1.5, 6, 60))
    place = [x+rng.uniform(-near, near) for x in at]; gun = [x+rng.uniform(-far, far) for x in at]
    wet = rng.getrandbits(1); u.mem_write(shot+0x2f8, w(wet*2)); u.mem_write(info+0x52c, w(1))
    u.mem_write(shooter+0x3c, f(*gun)); u.mem_write(shooter+0x564, f(*place)+w(since)); u.mem_write(shooter+0x814, w(steady*4)); u.mem_write(target+0x3c, f(*at))
    u.mem_write(0x593e54, w(difficulty)); u.mem_write(0x5a3ed8, w(now)); u.mem_write(thread+0x14, w(seed)); played.clear()
    u.mem_write(stack, w(stop, target, shot, target+0x3c)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(0x4c8840, stop, count=200000); assert u.reg_read(UC_X86_REG_EIP) == stop
    missed = u.reg_read(UC_X86_REG_EAX) & 255; misses += missed; assert played == ([78 if wet else 77] if missed else [])
    expected.append(w(missed)+bytes(u.mem_read(thread+0x14, 4)+u.mem_read(shooter+0x564, 16)))
    commands.append(w(seed, steady, difficulty, since, now)+f(*place, *gun, *at))
out = subprocess.check_output([str(root/'build/pc/Release/rf_near_miss_probe.exe')], input=b''.join(commands))
for n, want in enumerate(expected): assert out[n*24:n*24+24] == want, (n, out[n*24:n*24+24].hex(), want.hex())
print(dict(result='PASS', shots=len(expected), missed=misses))
