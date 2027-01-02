"""Compare how hard a Jeep, APC or Driller is to turn with RF.exe 422bbb..422c93."""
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
probe = str(root/'build/pc/Release/rf_vehicle_inertia_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(0, 0x1000); u.mem_map(data, 0x200000); u.mem_map(stop, 4096); stack = data+0x1f0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
rd = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
rf = lambda a, n: struct.unpack('<%df' % n, u.mem_read(a, 4*n))
entity, info = data+0x1000, data+0x4000
low, high = [0.0]*3, [0.0]*3
def hook(uc, address, size, user):
    if address == 0x503310:
        esp = uc.reg_read(UC_X86_REG_ESP); back, model, a, b = struct.unpack('<4I', uc.mem_read(esp, 16))
        uc.mem_write(a, f(*low)); uc.mem_write(b, f(*high)); uc.reg_write(UC_X86_REG_ESP, esp+4); uc.reg_write(UC_X86_REG_EIP, back)
u.hook_add(UC_HOOK_CODE, hook, begin=0x503310, end=0x503311)
from unicorn.x86_const import UC_X86_REG_ESI
rng = random.Random(0x422bbb); f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]
cases, expect = [], []
for case in range(3000):
    low[:] = [f32(-rng.uniform(.2, 5)) for _ in range(3)]; high[:] = [f32(rng.uniform(.2, 5)) for _ in range(3)]; mass = f32(rng.uniform(100, 20000))
    u.mem_write(entity, bytes(0x1800)); u.mem_write(entity+0x98, f(mass)); u.reg_write(UC_X86_REG_ESI, entity)
    u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f); u.emu_start(0x422bbb, 0x422c93, count=100000); assert u.reg_read(UC_X86_REG_EIP) == 0x422c93
    assert abs(rf(entity+0x88, 1)[0]-.2) < 1e-7
    cases.append(f(*low, *high, mass)); expect.append(rf(entity+0x9c, 9))
out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout; worst = 0
assert len(out) == len(cases)*36
for n, want in enumerate(expect):
    got = struct.unpack_from('<9f', out, n*36); scale = max(map(abs, want)); assert scale > 0
    off = max(abs(x-y) for x, y in zip(got, want))/scale; worst = max(worst, off); assert off < 1e-6, (n, off, got, want)
print('vehicle inertia PASS: %d hulls, worst %.1e' % (len(expect), worst))
