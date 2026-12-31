"""Run RF.exe 40fe10 (a prop at the end of its health) beside rf_prop_break_step and rf_prop_glass_shard, frame by frame."""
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
stack, thread, prop, kind, text = data+0xf0000, data+0x1000, data+0x2000, data+0x4000, data+0x5000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
i32 = lambda at: struct.unpack('<i', u.mem_read(at, 4))[0]
seen, made = [], []
EXPLODE, SHARDS, REPLACE, DEAD, DEBRIS = 1, 2, 4, 8, 16
def hook(m, address, size, context):
    esp = m.reg_read(UC_X86_REG_ESP); back, a, spawn = struct.unpack('<3I', m.mem_read(esp, 12)); value = 0
    if address == 0x577eef: value = thread
    elif address == 0x496840: row = bytes(m.mem_read(spawn, 0x40)); made.append(row[:0x20]+row[0x20:0x2c]+row[0x30:0x40])
    elif address == 0x436490: seen.append(EXPLODE)
    elif address == 0x4104a0: seen.append(REPLACE)
    elif address == 0x48ab40: seen.append(DEAD)
    elif address == 0x4133c0: seen.append(DEBRIS)
    m.reg_write(UC_X86_REG_EAX, value); m.reg_write(UC_X86_REG_ESP, esp+4); m.reg_write(UC_X86_REG_EIP, back)
for a in (0x577eef, 0x496840, 0x436490, 0x4104a0, 0x48ab40, 0x4133c0, 0x50f6a0): u.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
rng = random.Random(0x40fe10); commands, expected, counts = [], [], {}
u.mem_write(0x8568ac, w(64)); u.mem_write(text, b'debris.v3m\0')
for case in range(1200):
    now = rng.randrange(1, 0x3ff1a100-4000); flags = rng.choice((0, 0x10, 0x12, 6)); killing = rng.randrange(-1, 11); remains = rng.choice((-1, 5))
    explosion = rng.choice((-1, 0, 9)); particles = rng.choice((0, 0, 7)); cooled = rng.choice((now, now, now+rng.randrange(1, 50))); seed = rng.getrandbits(32)
    base = [rng.uniform(-100, 100) for _ in range(3)]; way = [rng.uniform(-1, 1) for _ in range(3)]; size = math.sqrt(sum(x*x for x in way)); way = list(struct.unpack('<3f', f(*[x/size for x in way])))
    u.mem_write(prop, bytes(0x300)); u.mem_write(kind, bytes(0x100)); u.mem_write(0x858cec+max(explosion, 0)*0xe0, w(particles))
    u.mem_write(kind+0x18, w(10, text)); u.mem_write(kind+0x58, w(explosion)); u.mem_write(kind+0x70, w(cooled)); u.mem_write(kind+0x74, w(flags)); u.mem_write(kind+0x98, w(-1))
    u.mem_write(prop+0x34, f(-1)); u.mem_write(prop+0x3c, f(*base)); u.mem_write(prop+0x48, f(1, 0, 0, 0, 1, 0, *[0, 0, 0])); u.mem_write(prop+0x48+0xc, f(*way))
    u.mem_write(prop+0x294, w(kind)); u.mem_write(prop+0x29c, w(remains, -1, -1, -1, killing, -1, -1, 0, -1)); u.mem_write(thread+0x14, w(seed))
    for step in range(12):
        before = i32(kind+0x70), u.mem_read(prop+0x2cc, 1)[0], i32(prop+0x2b4), struct.unpack('<I', u.mem_read(thread+0x14, 4))[0]
        seen.clear(); made.clear(); u.mem_write(0x5a3ed8, w(now))
        u.mem_write(stack, w(stop, prop)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
        u.emu_start(0x40fe10, stop, count=2000000); assert u.reg_read(UC_X86_REG_EIP) == stop
        act = sum(set(seen)) | (SHARDS if made else 0); assert len(made) in (0, 16)
        commands.append(w(flags, killing, remains >= 0, explosion, particles, now, *before)+f(*base, *way))
        expected.append((act, i32(kind+0x70), u.mem_read(prop+0x2cc, 1)[0], i32(prop+0x2b4), list(made), bytes(u.mem_read(thread+0x14, 4))))
        counts[act] = counts.get(act, 0)+1
        if act & DEAD: break
        now += rng.choice((16, 17, 33))
out = subprocess.check_output([str(root/'build/pc/Release/rf_prop_break_probe.exe')], input=b''.join(commands)); at = 0; worst = 0; shards = 0
for n, (act, timer, splintered, deadline, rows, state) in enumerate(expected):
    got = struct.unpack_from('<IiIi', out, at); at += 16; assert got == (act, timer, splintered, deadline), (n, got, act, timer, splintered, deadline)
    for row in rows:
        a, b = struct.unpack_from('<11f4I', out, at), struct.unpack('<11f4I', row); at += 60; shards += 1
        assert a[11:] == b[11:], (n, a, b)
        for x, y in zip(a[:11], b): worst = max(worst, abs(x-y)/max(1, abs(y))); assert abs(x-y) <= 1e-6*max(1, abs(y)), (n, a, b)
    assert out[at:at+4] == state, n; at += 4
assert at == len(out)
print(dict(result='PASS', props=1200, frames=len(expected), shards=shards, worst=worst, kinds=len(counts)))
