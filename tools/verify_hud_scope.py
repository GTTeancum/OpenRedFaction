"""Compare the rifle sights' overlay with what RF.exe 4ac3b0 and 4ac7a0 draw."""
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
stack, player = data+0xf0000, data+0x1000
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
signed = lambda x: x-(1 << 32) if x >> 31 else x
width, height, color, clip, drawn = 640, 480, 0, None, []
def hook(m, address, size, context):
    global color, clip
    esp = m.reg_read(UC_X86_REG_ESP); a = struct.unpack('<14I', m.mem_read(esp, 56)); value = clean = 0
    if address == 0x50cdb0: value = width
    elif address == 0x50cdc0: value = height
    elif address == 0x510630: m.mem_write(a[2], w(40 if a[1] > 2 else 128)); m.mem_write(a[3], w(128))
    elif address == 0x50cf80: color = a[4] << 24 | a[1] << 16 | a[2] << 8 | a[3]
    elif address == 0x50dbe0: drawn.append((0, *map(signed, a[1:5]), 0, 0, 0, 0, color))
    elif address == 0x50d250: right, bottom = a[10], a[11]; drawn.append((1, *map(signed, a[2:6]), right, bottom, 1-right, 1-bottom, color))
    elif address == 0x50d2a0:
        x, y = signed(a[2]), signed(a[3])
        if a[1] == 5: drawn.append((1, x, clip[1], 40, 40, 0, -y/128, 1, (40-y)/128, color)) # forty rows of the strip show
        else: drawn.append((1, x, y, 40, 128, 0, 0, 1, 1, color))
    elif address == 0x50cc60: clip = tuple(map(signed, a[1:5]))
    elif address == 0x50cd80:
        for p, v in zip(a[1:5], (0, 0, width, height)): m.mem_write(p, w(v))
    elif address == 0x411e00: clean = 24
    elif address == 0x426fc0: value = player
    m.reg_write(UC_X86_REG_EAX, value); m.reg_write(UC_X86_REG_ESP, esp+4+clean); m.reg_write(UC_X86_REG_EIP, a[0])
for a in (0x50cdb0, 0x50cdc0, 0x510630, 0x50cf80, 0x50dbe0, 0x50d250, 0x50d2a0, 0x50cc60, 0x50cd80, 0x411e00, 0x5735cd, 0x426fc0, 0x427020):
    u.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
u.mem_write(0x7c75d4, w(player))
for n, a in enumerate((0x5a0b38, 0x5a0b34, 0x5a0b3c, 0x5a0b40, 0x5a0b44)): u.mem_write(a, w(n+1))
rng = random.Random(0x4ac3b0); commands, expected = [], []
for case in range(1200):
    kind, (width, height) = case & 1, rng.choice(((640, 480), (800, 600), (1024, 768), (1280, 960), (720, 480)))
    zoom = struct.unpack('<f', struct.pack('<f', rng.choice((1, 12, rng.uniform(1, 12)))))[0]; drawn.clear()
    u.mem_write(player+0xf94, w(1)+struct.pack('<f', zoom)); u.mem_write(stack, w(stop, player))
    u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start((0x4ac3b0, 0x4ac7a0)[kind], stop, count=100000); assert u.reg_read(UC_X86_REG_EIP) == stop
    commands.append(struct.pack('<3If', kind, width, height, zoom)); expected.append(list(drawn))
out = subprocess.check_output([str(root/'build/pc/Release/rf_hud_scope_probe.exe')], input=b''.join(commands)); at = quads = 0
for n, want in enumerate(expected):
    count = struct.unpack_from('<I', out, at)[0]; at += 4; assert count == len(want), (n, count, len(want))
    for q in want:
        *v, argb, picture = struct.unpack_from('<8f2I', out, at); at += 40; quads += 1
        assert picture == q[0] and argb == q[9] and max(abs(x-y) for x, y in zip(v, q[1:9])) < 1e-4, (n, commands[n].hex(), v, hex(argb), q)
print(dict(result='PASS', overlays=len(expected), quads=quads))
