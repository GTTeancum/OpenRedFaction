"""Compare the rifle sights' magnification with RF.exe 4ad5e0, 4ad2d0 and 4ace20."""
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
stack, player, entity = data+0xf0000, data+0x1000, data+0x4000
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
held = blocked = 0; sound = []
def hook(m, address, size, context):
    esp = m.reg_read(UC_X86_REG_ESP); back = struct.unpack('<I', m.mem_read(esp, 4))[0]
    value = {0x426fc0: entity, 0x4a5910: 0, 0x4c8a80: 1, 0x430f40: held, 0x425250: blocked, 0x505560: 5}.get(address, 0)
    if address == 0x505560: sound.append(1)
    if address == 0x505a40: sound.append(2)
    m.reg_write(UC_X86_REG_EAX, value); m.reg_write(UC_X86_REG_ESP, esp+4); m.reg_write(UC_X86_REG_EIP, back)
for a in (0x426fc0, 0x427020, 0x4a5b30, 0x4a5910, 0x4c8a80, 0x430f40, 0x505a40, 0x505560, 0x4a9dc0, 0x428e60, 0x4adb60, 0x425250, 0x4290d0):
    u.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
u.mem_write(0x7c75d4, w(player)); u.mem_write(entity+0x200, w(-1))
def call(address):
    u.mem_write(stack, w(stop, player)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(address, stop, count=100000); assert u.reg_read(UC_X86_REG_EIP) == stop
rng = random.Random(0x4ad2d0); commands, expected = [], []
for game in range(200):
    u.mem_write(player+0xf94, bytes(8)); u.mem_write(0x5a0b30, w(-1)); held = 0
    for step in range(60):
        was = held; held = held ^ (rng.random() < .15); blocked = int(rng.random() < .1)
        seconds = struct.unpack('<f', struct.pack('<f', rng.choice((1/60, 1/30, rng.uniform(.004, .1)))))[0]
        u.mem_write(0x5a4014, struct.pack('<f', seconds)); sound.clear()
        if held and not was: call(0x4ad5e0)
        call(0x4ad2d0); call(0x4ace20)
        zooming, closing = u.mem_read(player+0xf94, 2); zoom = struct.unpack('<f', u.mem_read(player+0xf98, 4))[0]
        commands.append(struct.pack('<3If', step == 0, held, blocked, seconds))
        expected.append((zoom, zooming | closing, sound[-1] if sound else 0))
out = subprocess.check_output([str(root/'build/pc/Release/rf_weapon_scope_probe.exe')], input=b''.join(commands))
sounding = False # ending a sound that has ended already is nothing
for n, (zoom, active, heard) in enumerate(expected):
    z, fov, look, a, s = struct.unpack_from('<3f2I', out, n*20)
    assert a == active and z == zoom, (n, z, zoom, a, active)
    assert abs(fov-(90/zoom if zoom else 90)) < 1e-4
    if n % 60 == 0: sounding = False
    if not sounding: s, heard = s % 2, heard % 2
    assert s == heard, (n, s, heard, zoom)
    if s: sounding = s == 1
print(dict(result='PASS', steps=len(expected), zoomed=sum(1 for e in expected if e[0] > 1)))
