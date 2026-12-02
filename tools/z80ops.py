"""Z80 instruction decoder shared by the disassembler and the verifier assembler.

decode(mem, pc) returns an Insn whose `text` is a template with placeholders:
  {n}  8-bit immediate      {nn} 16-bit immediate     {mm} 16-bit (address)
  {e}  relative target      {d}  signed index offset  {p}  RST target
Only documented opcodes are decoded; anything else returns None.
"""
from dataclasses import dataclass, field

R = ['b', 'c', 'd', 'e', 'h', 'l', '(hl)', 'a']
RP = ['bc', 'de', 'hl', 'sp']
RP2 = ['bc', 'de', 'hl', 'af']
CC = ['nz', 'z', 'nc', 'c', 'po', 'pe', 'p', 'm']
ALU = ['add a,', 'adc a,', 'sub ', 'sbc a,', 'and ', 'xor ', 'or ', 'cp ']
ROT = ['rlc', 'rrc', 'rl', 'rr', 'sla', 'sra', None, 'srl']
ACC = ['rlca', 'rrca', 'rla', 'rra', 'daa', 'cpl', 'scf', 'ccf']
ED_MISC = {
    0x44: 'neg', 0x45: 'retn', 0x4D: 'reti', 0x46: 'im 0', 0x56: 'im 1', 0x5E: 'im 2',
    0x47: 'ld i,a', 0x4F: 'ld r,a', 0x57: 'ld a,i', 0x5F: 'ld a,r',
    0x67: 'rrd', 0x6F: 'rld',
    0xA0: 'ldi', 0xA1: 'cpi', 0xA2: 'ini', 0xA3: 'outi',
    0xA8: 'ldd', 0xA9: 'cpd', 0xAA: 'ind', 0xAB: 'outd',
    0xB0: 'ldir', 0xB1: 'cpir', 0xB2: 'inir', 0xB3: 'otir',
    0xB8: 'lddr', 0xB9: 'cpdr', 0xBA: 'indr', 0xBB: 'otdr',
}


@dataclass
class Insn:
    text: str
    length: int
    ops: dict = field(default_factory=dict)
    flow: str = 'next'          # next | jump | cjump | call | rst | ret | cret | ijump
    target: int = None


def _main(mem, pc):
    op = mem(pc)
    x, y, z = op >> 6, (op >> 3) & 7, op & 7
    p, q = y >> 1, y & 1
    n = mem(pc + 1)
    nn = n | mem(pc + 2) << 8
    rel = (pc + 2 + ((n ^ 0x80) - 0x80)) & 0xFFFF
    I = Insn
    if x == 1:
        return I('halt', 1) if op == 0x76 else I(f'ld {R[y]},{R[z]}', 1)
    if x == 2:
        return I(ALU[y] + R[z], 1)
    if x == 0:
        if z == 0:
            if y == 0:
                return I('nop', 1)
            if y == 1:
                return I("ex af,af'", 1)
            if y == 2:
                return I('djnz {e}', 2, {'e': rel}, 'cjump', rel)
            if y == 3:
                return I('jr {e}', 2, {'e': rel}, 'jump', rel)
            return I(f'jr {CC[y - 4]},{{e}}', 2, {'e': rel}, 'cjump', rel)
        if z == 1:
            return I(f'add hl,{RP[p]}', 1) if q else I(f'ld {RP[p]},{{nn}}', 3, {'nn': nn})
        if z == 2:
            if p < 2:
                r = RP[p]
                return I(f'ld a,({r})' if q else f'ld ({r}),a', 1)
            reg = 'hl' if p == 2 else 'a'
            t = f'ld {reg},({{mm}})' if q else f'ld ({{mm}}),{reg}'
            return I(t, 3, {'mm': nn})
        if z == 3:
            return I(('dec ' if q else 'inc ') + RP[p], 1)
        if z == 4:
            return I(f'inc {R[y]}', 1)
        if z == 5:
            return I(f'dec {R[y]}', 1)
        if z == 6:
            return I(f'ld {R[y]},{{n}}', 2, {'n': n})
        return I(ACC[y], 1)
    # x == 3
    if z == 0:
        return I(f'ret {CC[y]}', 1, flow='cret')
    if z == 1:
        if not q:
            return I(f'pop {RP2[p]}', 1)
        if p == 0:
            return I('ret', 1, flow='ret')
        if p == 1:
            return I('exx', 1)
        if p == 2:
            return I('jp (hl)', 1, flow='ijump')
        return I('ld sp,hl', 1)
    if z == 2:
        return I(f'jp {CC[y]},{{mm}}', 3, {'mm': nn}, 'cjump', nn)
    if z == 3:
        if y == 0:
            return I('jp {mm}', 3, {'mm': nn}, 'jump', nn)
        if y == 2:
            return I('out ({n}),a', 2, {'n': n})
        if y == 3:
            return I('in a,({n})', 2, {'n': n})
        if y == 1:
            return None
        return I([None, None, None, None, 'ex (sp),hl', 'ex de,hl', 'di', 'ei'][y], 1)
    if z == 4:
        return I(f'call {CC[y]},{{mm}}', 3, {'mm': nn}, 'call', nn)
    if z == 5:
        if not q:
            return I(f'push {RP2[p]}', 1)
        if p == 0:
            return I('call {mm}', 3, {'mm': nn}, 'call', nn)
        return None
    if z == 6:
        return I(ALU[y] + '{n}', 2, {'n': n})
    return I('rst {p}', 1, {'p': y * 8}, 'rst', y * 8)


def _cb(op):
    k, y, z = op >> 6, (op >> 3) & 7, op & 7
    if k == 0:
        return None if ROT[y] is None else f'{ROT[y]} {R[z]}'
    return f'{["bit", "res", "set"][k - 1]} {y},{R[z]}'


def _index(mem, pc, ix):
    op = mem(pc + 1)
    if op == 0xCB:
        d, sub = mem(pc + 2), mem(pc + 3)
        t = _cb(sub)
        if t is None or sub & 7 != 6:
            return None
        return Insn(t.replace('(hl)', f'({ix}{{d}})'), 4, {'d': d})
    if op in (0xDD, 0xED, 0xFD, 0xEB, 0xD9):
        return None
    base = _main(mem, pc + 1)
    if base is None:
        return None
    if '(hl)' in base.text:
        if base.flow == 'ijump':
            return Insn(f'jp ({ix})', 2, flow='ijump')
        d = mem(pc + 2)
        ops = {'d': d}
        if op == 0x36:
            ops['n'] = mem(pc + 3)
            return Insn(f'ld ({ix}{{d}}),{{n}}', 4, ops)
        return Insn(base.text.replace('(hl)', f'({ix}{{d}})'), 3, ops)
    # only instructions that really use HL take the prefix
    uses_hl = op in (0x09, 0x19, 0x29, 0x39, 0x21, 0x22, 0x23, 0x2A, 0x2B,
                     0xE1, 0xE3, 0xE5, 0xF9)
    if not uses_hl:
        return None
    base = _main(mem, pc + 1)
    ops = dict(base.ops)
    if 'nn' in ops or 'mm' in ops:
        v = mem(pc + 2) | mem(pc + 3) << 8
        ops = {k: v for k in ops}
    return Insn(base.text.replace('hl', ix), base.length + 1, ops, base.flow, base.target)


def decode(mem, pc):
    op = mem(pc)
    if op == 0xCB:
        t = _cb(mem(pc + 1))
        return None if t is None else Insn(t, 2)
    if op == 0xED:
        s = mem(pc + 1)
        if s in ED_MISC:
            flow = 'ret' if s in (0x45, 0x4D) else 'next'
            return Insn(ED_MISC[s], 2, flow=flow)
        if 0x40 <= s < 0x80:
            y, z = (s >> 3) & 7, s & 7
            p, q = y >> 1, y & 1
            if z == 2:
                return Insn(f'{"adc" if q else "sbc"} hl,{RP[p]}', 2)
            if z == 3 and p != 2:       # p == 2 duplicates the unprefixed form
                nn = mem(pc + 2) | mem(pc + 3) << 8
                t = f'ld {RP[p]},({{mm}})' if q else f'ld ({{mm}}),{RP[p]}'
                return Insn(t, 4, {'mm': nn})
            if z == 0 and y != 6:
                return Insn(f'in {R[y]},(c)', 2)
            if z == 1 and y != 6:
                return Insn(f'out (c),{R[y]}', 2)
        return None
    if op in (0xDD, 0xFD):
        return _index(mem, pc, 'ix' if op == 0xDD else 'iy')
    return _main(mem, pc)
