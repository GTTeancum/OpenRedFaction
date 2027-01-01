"""Compare the box of a radio message with RF.exe 439610, up to its drawing requests."""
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
probe = str(root/'build/pc/Release/rf_persona_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(0, 0x1000); u.mem_map(data, 0x200000); u.mem_map(stop, 4096); stack = data+0x1f0000
f = lambda *v: struct.pack('<%df' % len(v), *v)
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v))
rd = lambda a: struct.unpack('<I', u.mem_read(a, 4))[0]
rf = lambda a, n: struct.unpack('<%df' % n, u.mem_read(a, 4*n))
player, entity, host, font = (data+0x1000*i for i in range(1, 5))
drawn, state = [], {}
def back(m, eax): esp = m.reg_read(UC_X86_REG_ESP); m.reg_write(UC_X86_REG_EAX, eax & 0xffffffff); m.reg_write(UC_X86_REG_ESP, esp+4); m.reg_write(UC_X86_REG_EIP, rd(esp))
def arg(m, i): return rd(m.reg_read(UC_X86_REG_ESP)+4+4*i)
def color(m): state['c'] = [arg(m, i) & 255 for i in range(4)]; back(m, 0)
def color_of(m): state['c'] = list(m.mem_read(arg(m, 0), 4)); back(m, 0)
def alpha(m): state['c'] = state['c'][:3]+[arg(m, 0) & 255]; back(m, 0)
def note(kind, *which):
    def f(m): r, g, b, a = state['c']; drawn.append((kind, [arg(m, i) for i in which], a << 24 | r << 16 | g << 8 | b)); back(m, 0)
    return f
def wrap(m): u.mem_write(arg(m, 0), w(1)); u.mem_write(arg(m, 1), w(0)); state['wrap'] = (arg(m, 3), arg(m, 4)); back(m, 1)
def entities(m): state['n'] += 1; back(m, entity if state['n'] == 1 else host)
hooks = {0x426fc0: entities, 0x434460: lambda m: back(m, 1), 0x40a270: lambda m: back(m, state['low']), 0x42d780: lambda m: back(m, 0), 0x40a2f0: lambda m: back(m, 0),
    0x40a210: lambda m: back(m, 0), 0x50d000: color_of, 0x50d030: alpha, 0x50cf80: color, 0x50cdb0: lambda m: back(m, state['width']), 0x50cdc0: lambda m: back(m, 480),
    0x50dbe0: note('rect', 0, 1, 2, 3), 0x51fe50: note('name', 1, 2), 0x51feb0: note('text', 0, 1), 0x50d2a0: note('image', 1, 2), 0x51f4d0: lambda m: back(m, 12), 0x520810: wrap}
for at in hooks: u.hook_add(UC_HOOK_CODE, lambda m, a, s, c: hooks[a](m), begin=at, end=at)
rng = random.Random(0x439610); f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]; cases, expect = [], []; gone = 0
rgba = lambda c: bytes((c >> 16 & 255, c >> 8 & 255, c & 255, c >> 24))
for case in range(3000):
    fade = f32(rng.choice([1, rng.random(), rng.random()])); target = rng.choice([0., 1.]); seconds = f32(rng.uniform(0, .1)); top, lowered = rng.randint(0, 40), rng.randint(0, 370)
    c = [rng.getrandbits(32) for _ in range(3)]; state.update(n=0, low=rng.random() < .5, width=rng.choice([640, 800, 1024]), c=[0]*4); persona = rng.randrange(10); drawn.clear()
    u.mem_write(0x597290, f(fade)); u.mem_write(0x59728c, f(target)); u.mem_write(0x5a4014, f(seconds)); u.mem_write(0x6384c4, w(persona)); u.mem_write(0x6377dc, w(top)); u.mem_write(0x63780c, w(lowered)); u.mem_write(0x6377f0, w(250))
    for at, x in zip((0x6379ec, 0x6373b4, 0x637554), c): u.mem_write(at, rgba(x))
    entry = 0x6384d0+persona*296; u.mem_write(entry, bytes(296)); u.mem_write(entry+0x124, w(0xffffffff)); u.mem_write(entry+0x24, b'words\0')
    u.mem_write(stack, w(stop, player)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(0x439610, stop, count=200000); assert u.reg_read(UC_X86_REG_EIP) == stop
    cases.append(f(fade, target, seconds)+w(top, lowered if state['low'] else 0, state['width'], *c)); expect.append((rf(0x597290, 1)[0], [(k, list(a), x) for k, a, x in drawn])); gone += not drawn
    if drawn: assert state['wrap'] == (250, 8)
out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout; size = 4+6*20+6*4+8; assert len(out) == size*len(cases)
for n, (fade, want) in enumerate(expect):
    at = n*size; assert struct.unpack_from('<f', out, at)[0] == fade
    rects = [struct.unpack_from('<5I', out, at+4+20*i) for i in range(6)]; name, text, image = (list(struct.unpack_from('<2I', out, at+124+8*i)) for i in range(3)); nc, tc = struct.unpack_from('<2I', out, at+148)
    have = [('rect', list(r[:4]), r[4]) for r in rects]+[('name', name, nc), ('text', text, tc), ('image', image, tc)]
    if want: assert have == want, (n, have, want)
    else: assert fade <= 0
print('persona PASS: %d boxes, %d gone' % (len(cases)-gone, gone))
