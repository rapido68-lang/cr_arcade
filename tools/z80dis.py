#!/usr/bin/env python3
"""Recursive-descent disassembler for the Crush Roller program ROMs.

usage: z80dis.py <roms_dir> <symbols.txt> <out.asm> [--report]

symbols.txt directives (addresses in hex, `;` starts a comment that is copied
into the listing):

  code  ADDR NAME                 entry point / named routine
  data  ADDR END  NAME            bytes (END is exclusive)
  words ADDR END  NAME            pointer table
  jtab  ADDR END  NAME            pointer table whose targets are code
  text  ADDR END  NAME            characters stored backwards in ROM
  fill  ADDR END  NAME            unused area
  label ADDR NAME                 name an address (also used for immediates)
  ref   ADDR NAME                 use NAME for the 16-bit immediate at ADDR
  ram   ADDR NAME                 name a RAM or I/O address
  note  ADDR                      comment placed above ADDR
  inline RST                      this RST is followed by inline data (no return)
  strcall ADDR                    calls to ADDR are followed by an inline block
                                  [length, dest lo, dest hi, bytes...]
"""
import sys
from pathlib import Path

from z80ops import decode

ROM_SIZE = 0x4000


class Symbols:
    def __init__(self, path):
        self.code, self.areas, self.names, self.ram = {}, {}, {}, {}
        self.notes, self.refs, self.inline = {}, {}, set()
        self.strcall = set()
        for num, line in enumerate(Path(path).read_text(encoding='utf-8').splitlines(), 1):
            body, _, comment = line.partition(';')
            f = body.split()
            if not f:
                continue
            kind, comment = f[0], comment.strip()
            try:
                if kind == 'inline':
                    self.inline.add(int(f[1], 16))
                    continue
                a = int(f[1], 16)
                if kind == 'strcall':
                    self.strcall.add(a)
                    continue
                if kind == 'code':
                    self.code[a] = f[2]
                    self.names[a] = f[2]
                elif kind in ('data', 'words', 'jtab', 'text', 'fill'):
                    self.areas[a] = (kind, int(f[2], 16), f[3])
                    self.names[a] = f[3]
                elif kind == 'label':
                    self.names[a] = f[2]
                elif kind == 'ref':
                    self.refs[a] = f[2]
                elif kind == 'ram':
                    self.ram[a] = f[2]
                elif kind != 'note':
                    raise ValueError(f'unknown directive {kind}')
                if comment:
                    self.notes.setdefault(a, []).append(comment)
            except (IndexError, ValueError) as e:
                sys.exit(f'{path}:{num}: {e}')


def load_rom(d):
    rom = b''.join((Path(d) / f'cr{i}.bin').read_bytes() for i in range(1, 5))
    assert len(rom) == ROM_SIZE
    return rom


def trace(rom, sym):
    mem = lambda a: rom[a] if a < ROM_SIZE else 0
    blocked = set()
    for a, (kind, end, _) in sym.areas.items():
        blocked.update(range(a, end))
    todo = [0, 0x38] + list(sym.code)
    xref = {}                                   # target -> strongest kind
    for a, (kind, end, _) in sym.areas.items():
        if kind == 'jtab':
            for p in range(a, end, 2):
                t = rom[p] | rom[p + 1] << 8
                todo.append(t)
                xref.setdefault(t, 'loc')
    insns, owner = {}, {}
    problems = []
    while todo:
        pc = todo.pop()
        while 0 <= pc < ROM_SIZE and pc not in insns and pc not in blocked:
            i = decode(mem, pc)
            if i is None or pc + i.length > ROM_SIZE:
                problems.append(f'undecodable at {pc:04X}')
                break
            span = range(pc, pc + i.length)
            if any(b in owner or b in blocked for b in span):
                problems.append(f'overlap at {pc:04X}')
                break
            insns[pc] = i
            for b in span:
                owner[b] = pc
            if i.target is not None and i.target < ROM_SIZE:
                kind = 'sub' if i.flow in ('call', 'rst') else 'loc'
                if kind == 'sub' or i.target not in xref:
                    xref[i.target] = kind
                todo.append(i.target)
            # "ld ix,nn / jp x" is a stackless call: nn is the continuation
            if i.text in ('ld ix,{nn}', 'ld iy,{nn}') and mem(pc + i.length) == 0xC3:
                todo.append(i.ops['nn'])
                xref.setdefault(i.ops['nn'], 'loc')
                sym.refs.setdefault(pc, f'loc_{i.ops["nn"]:04x}')
            if i.flow in ('jump', 'ret', 'ijump'):
                break
            if i.flow == 'rst' and i.target in sym.inline:
                break
            pc += i.length
            if i.flow == 'call' and i.target in sym.strcall:
                end = pc + 3 + rom[pc]
                sym.areas[pc] = ('str', end, f'str_{pc:04x}')
                sym.names[pc] = f'str_{pc:04x}'
                blocked.update(range(pc, end))
                pc = end
    return insns, xref, problems


def render(rom, sym, insns, xref):
    # every address that can carry a label
    starts = set(insns)
    for a, (kind, end, _) in sym.areas.items():
        starts.add(a)
    labels = {}
    for t, kind in xref.items():
        if t in insns:
            labels[t] = f'{kind}_{t:04x}'
    labels.update({a: n for a, n in sym.names.items() if a < ROM_SIZE})

    equs = {}

    def addr(v, kind, pc):
        if kind == 'nn':
            if pc in sym.refs:
                return sym.refs[pc]
            if v in sym.ram:
                equs[sym.ram[v]] = v
                return sym.ram[v]
            return f'${v:04x}'
        if v in labels and v < ROM_SIZE:
            return labels[v]
        if v in sym.ram:
            equs[sym.ram[v]] = v
            return sym.ram[v]
        return f'${v:04x}'

    def operand(i, pc):
        out = {}
        for k, v in i.ops.items():
            if k == 'n':
                out[k] = f'${v:02x}'
            elif k == 'd':
                s = (v ^ 0x80) - 0x80
                out[k] = f'{"-" if s < 0 else "+"}${abs(s):02x}'
            elif k == 'p':
                out[k] = f'${v:02x}'
            else:
                out[k] = addr(v, k, pc)
        return i.text.format(**out)

    body = []
    used = set()                                # labels actually emitted

    def label_line(a):
        if a in sym.notes:
            body.append('')
            body.extend(f'; {c}' for c in sym.notes[a])
        if a in labels:
            if labels[a].startswith('sub_') and a not in sym.notes:
                body.append('')
            body.append(f'{labels[a]}:')
            used.add(a)

    def data_lines(a, end, kind, extra=None):
        while a < end:
            stop = min(end, a + (2 if kind in ('words', 'jtab') else 16))
            for b in range(a + 1, stop):        # break at inner labels
                if b in labels or b in sym.notes:
                    stop = b
                    break
            chunk = rom[a:stop]
            if kind in ('words', 'jtab') and len(chunk) == 2:
                v = chunk[0] | chunk[1] << 8
                line = f'    dw {addr(v, "mm", a)}'
            else:
                line = '    db ' + ','.join(f'${b:02x}' for b in chunk)
            note = f'{a:04x}'
            if kind == 'text':
                shown = ''.join(' ' if b == 0x40 else chr(b) if 32 <= b < 127 else '.'
                                for b in reversed(chunk))
                note += f'  "{shown}" (read backwards)'
            if extra:
                note += '  ' + extra
                extra = None
            body.append(f'{line:<48}; {note}')
            a = stop
            if a < end:
                label_line(a)

    def string_block(a, end):
        dst = rom[a + 1] | rom[a + 2] << 8
        text = ''.join(' ' if b == 0x40 else chr(b) if 48 <= b < 91 else '.'
                       for b in reversed(rom[a + 3:end]))
        body.append(f'    {f"db ${rom[a]:02x}":<44}; {a:04x}  length')
        body.append(f'    {f"dw ${dst:04x}":<44}; video address')
        data_lines(a + 3, end, 'data', f'"{text}" backwards')

    pc = 0
    while pc < ROM_SIZE:
        label_line(pc)
        if pc in sym.areas:
            kind, end, _ = sym.areas[pc]
            if kind == 'str':
                string_block(pc, end)
            else:
                data_lines(pc, end, kind)
            pc = end
        elif pc in insns:
            i = insns[pc]
            raw = rom[pc:pc + i.length].hex(' ')
            body.append(f'    {operand(i, pc):<44}; {pc:04x}  {raw}')
            pc += i.length
        else:                                   # never reached: unclassified
            end = pc + 1
            while (end < ROM_SIZE and end not in starts and end not in labels
                   and end not in sym.notes):
                end += 1
            body.append('    ; unclassified')
            data_lines(pc, end, 'data')
            pc = end

    # labels that fall inside an instruction become equates
    inner = {labels[a]: a for a in labels if a not in used}
    head = ['; Crush Roller (bootleg "crushbl") -- Z80 program, 0000-3FFF',
            '; Generated by tools/z80dis.py from disasm/symbols.txt. Do not edit.', '']
    for name, v in sorted({**equs, **inner}.items(), key=lambda kv: kv[1]):
        head.append(f'{name:<24} equ ${v:04x}')
    head += ['', '    org $0000']
    return '\n'.join(head + body) + '\n'


def report(rom, sym, insns, problems):
    code = set()
    for a, i in insns.items():
        code.update(range(a, a + i.length))
    data = set()
    for a, (kind, end, _) in sym.areas.items():
        data.update(range(a, end))
    print(f'instructions {len(insns)}  code {len(code)}  declared data {len(data)}  '
          f'unclassified {ROM_SIZE - len(code | data)}')
    a = 0
    while a < ROM_SIZE:
        if a in code or a in data:
            a += 1
            continue
        e = a
        while e < ROM_SIZE and e not in code and e not in data:
            e += 1
        print(f'  gap {a:04X}-{e:04X} ({e - a})')
        a = e
    for p in sorted(set(problems)):
        print('  !', p)


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__)
    rom = load_rom(sys.argv[1])
    sym = Symbols(sys.argv[2])
    insns, xref, problems = trace(rom, sym)
    Path(sys.argv[3]).write_text(render(rom, sym, insns, xref), encoding='utf-8', newline='\n')
    if '--report' in sys.argv:
        report(rom, sym, insns, problems)


if __name__ == '__main__':
    main()
