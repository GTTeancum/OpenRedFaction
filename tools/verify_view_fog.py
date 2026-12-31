"""Compare which fog a view gets with RF.exe 431d1c..431f5b, 4ce080, 4bcc10 and 4bcc20."""
import hashlib, random, struct, subprocess, sys
from pathlib import Path
import pefile
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/'local/python'))
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_EIP, UC_X86_REG_EDI, UC_X86_REG_FPCW
exe = root/'Installed_Game/RF.exe'
assert hashlib.sha256(exe.read_bytes()).hexdigest() == 'b8fb9ab4c9bfc6f2868c30839d6cfc69f84b8c25d7e54eee1325f5b633c9b836'
image = pefile.PE(str(exe)).get_memory_mapped_image()
probe = str(root/'build/pc/Release/rf_view_fog_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(data, 0x100000); u.mem_map(stop, 4096)
stack, room = data+0xf0000, data+0x1000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]
seen = {}
def hook(m, address, length, context):
    esp = m.reg_read(UC_X86_REG_ESP)
    if address == 0x518060: seen['clip'], = struct.unpack('<f', m.mem_read(esp+4, 4))
    elif address == 0x50e020: seen['fog'] = struct.unpack('<4I2f', m.mem_read(esp+4, 24))
    else: seen['clear'] = struct.unpack('<4I', m.mem_read(esp+4, 16)); m.emu_stop(); return
    m.reg_write(UC_X86_REG_ESP, esp+4); m.reg_write(UC_X86_REG_EIP, struct.unpack('<I', m.mem_read(esp, 4))[0])
for a in (0x518060, 0x50e020, 0x50cf80): u.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
def call(address):
    u.mem_write(stack, w(stop)); u.reg_write(UC_X86_REG_ESP, stack); u.emu_start(address, stop, count=1000)
rng = random.Random(0x431d1c); blob = b''; want = []
for case in range(6000):
    level = [rng.randrange(256) for _ in range(4)]; room_color = [rng.randrange(256) for _ in range(4)]
    near = f32(rng.uniform(0, 20)); far = f32(rng.choice((0, -1, rng.uniform(1, 400), rng.uniform(1, 400))))
    count = rng.randrange(5); switches = rng.getrandbits(4); wet = rng.randrange(2)
    visibility = f32(rng.uniform(1, 120)); low = f32(rng.uniform(-50, 50)); depth = f32(rng.uniform(0, 30))
    surface = f32(low+depth) if rng.random() < .2 else low+depth+rng.uniform(-8, 8); eye = f32(surface)
    u.mem_write(0x64600c, bytes(level)); u.mem_write(0x646010, f(near, far, far)); u.mem_write(0x64601d, b'\0')
    for i in range(count): call(0x4bcc10 if switches >> i & 1 else 0x4bcc20)
    u.mem_write(room, b'\0'*0x200); u.mem_write(room+0xc, f(low)); u.mem_write(room+0x184, bytes([wet]))
    u.mem_write(room+0x188, f(depth)); u.mem_write(room+0x18c, bytes(room_color)); u.mem_write(room+0x190, f(visibility))
    u.mem_write(0x62fd90, f(0, eye, 0)); u.mem_write(0x637090, w(0)); u.mem_write(0x59614c, w(-1)); u.mem_write(0x596144, b'\1')
    seen.clear(); u.reg_write(UC_X86_REG_EDI, room); u.reg_write(UC_X86_REG_FPCW, 0x27f); u.reg_write(UC_X86_REG_ESP, stack-0x400)
    u.emu_start(0x431d1c, 0x431fa1, count=5000)
    if 'fog' in seen:
        on, r, g, b, start, end = seen['fog']; assert on == 1 and seen['clip'] == end and seen['clear'][:3] == (r, g, b)
        want.append(((r, g, b), end))
    else: want.append(None)
    blob += bytes(level)+f(near, far)+w(switches, count, wet)+bytes(room_color)+f(visibility, low, depth, eye)
got = subprocess.run([probe], input=blob, stdout=subprocess.PIPE, check=True).stdout
assert len(got) == 12*len(want); tally = [0, 0, 0]
for i, expected in enumerate(want):
    kind, r, g, b, _, distance = struct.unpack_from('<I4Bf', got, 12*i); tally[kind] += 1
    assert (None if not kind else ((r, g, b), distance)) == expected, (i, kind, (r, g, b), distance, expected)
print('PASS: %d views: %d clear, %d level fog, %d under a liquid; colour and distance identical' % (len(want), *tally))
