"""Play the final bomb's panel in RF.exe 43b220/43b800 and in the port, step by step."""
import hashlib, random, struct, subprocess, sys
from pathlib import Path
import pefile
root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root/'local/python'))
from unicorn import Uc, UC_ARCH_X86, UC_MODE_32, UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_ESP, UC_X86_REG_EIP, UC_X86_REG_EAX, UC_X86_REG_FPCW
exe = root/'Installed_Game/RF.exe'
assert hashlib.sha256(exe.read_bytes()).hexdigest() == 'b8fb9ab4c9bfc6f2868c30839d6cfc69f84b8c25d7e54eee1325f5b633c9b836'
image = pefile.PE(str(exe)).get_memory_mapped_image()
probe = str(root/'build/pc/Release/rf_defuse_probe.exe')
u = Uc(UC_ARCH_X86, UC_MODE_32)
u.mem_map(0x400000, (len(image)+4095)//4096*4096); u.mem_write(0x400000, image)
data, stop = 0x30000000, 0x3fff0000
u.mem_map(data, 0x100000); u.mem_map(stop, 4096)
stack, thread = data+0xf0000, data+0x1000
w = lambda *v: struct.pack('<%dI' % len(v), *(x & 0xffffffff for x in v)); f = lambda *v: struct.pack('<%df' % len(v), *v)
arg = lambda n: struct.unpack('<I', u.mem_read(u.reg_read(UC_X86_REG_ESP)+4*n, 4))[0]
def text(p):
    out = b''
    while u.mem_read(p, 1) != b'\0': out += bytes(u.mem_read(p, 1)); p += 1
    return out.decode()
names = [n for n in ['BOMBBACKGROUND.tga', 'bomb_defuse_red_glow.tga', 'bomb_defuse_green_glow.tga', 'bomb_defuse_door.tga'] +
         ['bomb_defuse_digit_small_%d.tga' % i for i in range(10)] + ['bomb_defuse_digit_colon.tga', 'bomb_defuse_digit_period.tga'] +
         [d+s+'.tga' for s in ('dull', 'bright') for d in ('up', 'right', 'left', 'down')] + ['bomb_'+d+'.tga' for d in ('up', 'right', 'left', 'down')]]
keys = [0xc8, 0xcd, 0xcb, 0xd0]
draws, sounds, pressed, held, difficulty = [], [], [4], [4], [0]
def hook(m, address, length, context):
    r = 0
    if address == 0x50f6a0: name = text(arg(1)); r = 1000+names.index(name) if name in names else 999
    elif address == 0x4369d0: r = difficulty[0]
    elif address == 0x510630: k = arg(1)-1000; m.mem_write(arg(2), w(20+k)); m.mem_write(arg(3), w(60-k))
    elif address == 0x50d250: draws.append((arg(1)-1000,)+struct.unpack('<8i', m.mem_read(m.reg_read(UC_X86_REG_ESP)+8, 32)))
    elif address == 0x505560: sounds.append(arg(1)); r = 7000+arg(1)
    elif address == 0x505a40: sounds.append(-arg(1))
    elif address == 0x5054b0: r = 100+text(arg(1)).count('')
    elif address == 0x50cdb0: r = 640
    elif address == 0x50cdc0: r = 480
    elif address == 0x51f140: r = int(pressed[0] < 4 and keys[pressed[0]] == arg(1))
    elif address == 0x51f220: r = int(held[0] < 4 and keys[held[0]] == arg(1))
    elif address == 0x505c00: r = 1
    elif address == 0x4a4dd0: sounds.append('kill')
    elif address == 0x434190: sounds.append('faded')
    elif address == 0x577eef: r = thread
    esp = m.reg_read(UC_X86_REG_ESP); back, = struct.unpack('<I', m.mem_read(esp, 4))
    m.reg_write(UC_X86_REG_EAX, r); m.reg_write(UC_X86_REG_ESP, esp+4); m.reg_write(UC_X86_REG_EIP, back)
for a in (0x50f6a0, 0x4369d0, 0x510630, 0x50d250, 0x50cf80, 0x50dbe0, 0x505560, 0x505a40, 0x5054b0, 0x5054d0, 0x50cdb0, 0x50cdc0, 0x51f140, 0x51f220,
          0x51e5d0, 0x51e530, 0x51e450, 0x51dc70, 0x50cc60, 0x50cd80, 0x51feb0, 0x505c00, 0x4a4dd0, 0x434190, 0x4363b0, 0x577eef): u.hook_add(UC_HOOK_CODE, hook, begin=a, end=a)
def call(address, *args):
    u.mem_write(stack, w(stop, *args)); u.reg_write(UC_X86_REG_ESP, stack); u.reg_write(UC_X86_REG_FPCW, 0x27f)
    u.emu_start(address, stop, count=1000000); assert u.reg_read(UC_X86_REG_EIP) == stop
def word(p, k='I'): return struct.unpack('<'+k, u.mem_read(p, 4))[0]
rng = random.Random(0x43b800); cases, expected = [], []; games = {'solved': 0, 'lost': 0}
for game in range(24):
    difficulty[0], seed = game % 4, rng.randrange(1 << 32); u.mem_write(0x175460c, w(seed)); sounds.clear(); held[0] = 4
    call(0x43b220, 0); solution = [word(0x63914c+4*i) for i in range(4)]+[word(0x6390d8+4*i) for i in range(7)]
    cases.append(w(1, difficulty[0], seed, 4, 4)+f(0, 0)); expected.append((None, solution, None)); skill = rng.choice((.99, .9, .5, 0))
    for step in range(700):
        dt = struct.unpack('<f', f(rng.uniform(.005, .05)))[0]; left = 0.0
        inner, at = u.mem_read(0x639120, 1)[0], word(0x639118)
        if step == 400: left = 9.5
        if step == 520 or (skill < .9 and step == 300): left = .02
        pressed[0] = 4
        if rng.random() < .15 and at < (7 if inner else 4): want = solution[4*inner+at]; pressed[0] = want if rng.random() < skill else rng.randrange(4)
        held[0] = pressed[0] if pressed[0] < 4 or rng.random() < .5 else held[0]
        if left: u.mem_write(0x6391b4, f(left)); left = word(0x6391b4, 'f')
        u.mem_write(0x5a4014, f(dt)); draws.clear(); sounds.clear(); call(0x43b800, 0)
        cases.append(w(0, 0, 0, pressed[0], held[0])+f(dt, left))
        state = (word(0x6391b4, 'f'), word(0x639110, 'f'), word(0x6391c8, 'f'), u.mem_read(0x639120, 1)[0], word(0x639118), u.mem_read(0x6391b0, 1)[0], u.mem_read(0x639108, 1)[0], u.mem_read(0x6390d0, 1)[0], u.mem_read(0x6390d1, 1)[0])
        want = 0
        for s in sounds: want |= {52: 1, 53: 2, 56: 4, 54: 4, 57: 8, -7055: 0, 'kill': 32, 'faded': 64}.get(s, 0) if not (isinstance(s, int) and 100 < s < 200) else 0
        cue = [i for i in range(3)]; played = sum(1 for s in sounds if isinstance(s, int) and 100 < s < 200)
        expected.append(((want, played, state), None, list(draws)))
        if 'faded' in sounds: games['lost'] += 1; break
        if u.mem_read(0x639108, 1)[0] and rng.random() < .1: games['solved'] += 1; break
out = subprocess.run([probe], input=b''.join(cases), capture_output=True, check=True).stdout
size = 4+12+28+12+4+32*28; assert len(out) == size*len(cases), (len(out), size*len(cases)); drawn = 0
for i, (check, solution, pictures) in enumerate(expected):
    r = out[size*i:size*(i+1)]
    if solution: assert list(r[44:55]) == solution, (i, list(r[44:55]), solution); continue
    want, played, state = check; events, = struct.unpack_from('<I', r); floats = struct.unpack_from('<3f', r, 4); flags = struct.unpack_from('<7I', r, 16)
    assert events & 0x6f == want and bin(events >> 7).count('1') == played, (i, hex(events), hex(want), played)
    assert floats == state[:3] and flags[:6] == state[3:9], (i, floats, flags, state)
    count, = struct.unpack_from('<I', r, 56); mine = [struct.unpack_from('<Iiiiiii', r, 60+28*k) for k in range(count)]; theirs = [(d[0],)+d[1:5]+d[7:9] for d in pictures]
    assert mine == theirs, (i, [(a, b) for a, b in zip(mine, theirs) if a != b][:3], len(mine), len(theirs)); drawn += count
assert games['solved'] and games['lost']
print('PASS %d steps in %d games (%d solved, %d lost), %d pictures placed' % (len(cases)-24, 24, games['solved'], games['lost'], drawn))
