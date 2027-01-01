"""Compare the brackets around a switch with RF.exe 438a90, up to its line requests (50d770)."""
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
probe = str(root/'build/pc/Release/rf_switch_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(0, 0x1000); u.mem_map(data, 0x200000); u.mem_map(stop, 4096); stack = data+0x1f0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
rd = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
rf = lambda a, n: struct.unpack('<%df' % n, u.mem_read(a, 4*n))
player, entity, prop, room, trigger = (data+0x1000*i for i in range(1, 6))
lines, colors, state = [], [], {}
def back(m, eax, pop=0):
    esp = m.reg_read(UC_X86_REG_ESP); m.reg_write(UC_X86_REG_EAX, eax); m.reg_write(UC_X86_REG_ESP, esp+4); m.reg_write(UC_X86_REG_EIP, rd(esp))
def arg(m, i): return rd(m.reg_read(UC_X86_REG_ESP)+4+4*i)
def project(m):
    at = rf(arg(m, 0), 3); state['asked'] += 1
    if state['asked'] == 2 and state['off']: return back(m, 0)
    u.mem_write(arg(m, 1), f(320+at[0]*40)); u.mem_write(arg(m, 2), f(240-at[1]*40)); back(m, 1)
def line(m): lines.append(rf(m.reg_read(UC_X86_REG_ESP)+4, 4)); back(m, 0)
def color(m): colors.append(tuple(arg(m, i) for i in range(4))); back(m, 0)
hooks = {0x426fc0: lambda m: back(m, entity), 0x40a0e0: lambda m: back(m, prop), 0x40a490: lambda m: back(m, room), 0x4c08e0: lambda m: back(m, trigger),
    0x4bf620: lambda m: back(m, 1), 0x498e80: lambda m: back(m, state['hidden']), 0x518b60: project, 0x4c06d0: lambda m: back(m, state['usable']),
    0x50cf80: color, 0x50d770: line}
for at, what in hooks.items(): u.hook_add(UC_HOOK_CODE, lambda m, a, s, c: hooks[a](m), begin=at, end=at)
rng = random.Random(0x438a90); f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]; cases, expect = [], []
u.mem_write(room+0x161, b'\x01'); u.mem_write(0x6384b8, w(1))
for case in range(3000):
    at = [f32(rng.uniform(-6, 6)), f32(rng.uniform(-5, 5)), f32(rng.uniform(1, 9))]; radius = f32(rng.uniform(.1, 2)); t = f32(rng.uniform(0, 4000))
    state.update(asked=0, off=rng.random() < .4, hidden=rng.random() < .1, usable=rng.random() < .6); hidden = state['hidden'] or at[2] < 0
    u.mem_write(entity+0x48, f(1, 0, 0, 0, 1, 0, 0, 0, 1)); u.mem_write(entity+0x7d4, f(0, 0, 0)); u.mem_write(entity+0x7f8, f(0, 0, 1))
    u.mem_write(prop+0x3c, f(*at)); u.mem_write(prop+0x78, f(radius)); u.mem_write(trigger+0x294, w(0)); u.mem_write(0x6460f4, f(t)); u.mem_write(0x175460c, w(3*case))
    u.mem_write(0x6382b8, w(1, 2, 0xffffffff, 0)); lines.clear(); colors.clear()
    u.mem_write(stack, w(stop, player)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(0x438a90, stop, count=200000); assert u.reg_read(UC_X86_REG_EIP) == stop
    if hidden: assert not lines and not colors; continue
    assert len(lines) == 8 and colors == [(0x20, 0xc0, 0x20, 0xff)]+([] if state['usable'] else [(0xc0, 0x20, 0x20, 0x80)]), colors
    side = -1 if state['off'] else 1; edge = [f32(320+f32(at[0]+side*f32(f32(radius*f32(.6))))*40), f32(240-f32(at[1]+side*f32(radius*f32(.6)))*40)]
    cases.append(f(320+at[0]*40, 240-at[1]*40, *edge)+w(state['off'])+f(t)); expect.append([x for l in lines for x in l])
out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout; worst = 0
for n, want in enumerate(expect):
    for x, y in zip(struct.unpack_from('<32f', out, n*128), want): worst = max(worst, abs(x-y)); assert abs(x-y) <= 1e-3, (n, x, y)
print('switch PASS: %d shown, %d hidden, worst %.2g pixels' % (len(cases), 3000-len(cases), worst))
