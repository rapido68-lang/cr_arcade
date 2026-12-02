#!/usr/bin/env python3
"""Minimal two-pass assembler for the syntax z80dis.py emits; used to prove that
disasm/crush.asm still rebuilds the original ROM byte for byte.

usage: z80asm.py <in.asm> [--compare <roms_dir>] [-o out.bin]
"""
import re
import sys
from pathlib import Path

from z80ops import decode

NUM = re.compile(r'\$[0-9a-f]+')
SLOT = re.compile(r'\{(n|nn|mm|e|d|p)\}')


def build_table():
    """List of (regex, {kind: byte offset}, prototype bytes, length)."""
    seqs = [[a] for a in range(256) if a not in (0xCB, 0xDD, 0xED, 0xFD)]
    for pre in (0xCB, 0xED, 0xDD, 0xFD):
        seqs += [[pre, b] for b in range(256) if not (pre in (0xDD, 0xFD) and b == 0xCB)]
    for pre in (0xDD, 0xFD):
        seqs += [[pre, 0xCB, 0, b] for b in range(256)]
    table = {}
    for s in seqs:
        buf = s + [0] * (4 - len(s))
        i = decode(lambda a: buf[a] if a < len(buf) else 0, 0)
        if i is None or len(s) > i.length:
            continue
        proto = buf[:i.length]
        if i.text == 'rst {p}':
            table[f'rst ${s[0] & 0x38:02x}'] = (proto, {})
            continue
        # operand byte positions follow from the instruction shape
        pos = {}
        kinds = SLOT.findall(i.text)
        if 'd' in kinds:
            pos['d'] = 2
        for k in kinds:
            if k == 'n':
                pos[k] = 3 if 'd' in kinds else i.length - 1
            elif k == 'e':
                pos[k] = 1
            elif k in ('nn', 'mm'):
                pos[k] = i.length - 2
        table.setdefault(i.text, (proto, pos))
    patterns = []
    for text, (proto, pos) in table.items():
        rx = re.escape(text)
        rx = rx.replace(r'\{d\}', r'(?P<d>[+-]\$[0-9a-f]{2})')
        for k in ('nn', 'mm', 'e', 'n'):
            rx = rx.replace(r'\{' + k + r'\}', rf'(?P<{k}>\$[0-9a-f]+|[A-Za-z_]\w*)')
        patterns.append((re.compile(rx + r'\Z'), proto, pos, bool(pos), text))
    # literal forms first so that e.g. "ld a,i" is not read as "ld a,{n}"
    patterns.sort(key=lambda p: (p[3], -len(SLOT.sub('', p[4]))))
    return patterns


def assemble(text):
    patterns = build_table()
    symbols, lines = {}, []
    for num, raw in enumerate(text.splitlines(), 1):
        line = raw.split(';')[0].strip()
        if not line:
            continue
        m = re.match(r'(\w+)\s+equ\s+\$([0-9a-f]+)\Z', line)
        if m:
            symbols[m[1]] = int(m[2], 16)
        else:
            lines.append((num, line))

    def value(tok, num):
        if tok.startswith('$'):
            return int(tok[1:], 16)
        if tok not in symbols:
            sys.exit(f'line {num}: unknown symbol {tok}')
        return symbols[tok]

    # pass 1: addresses
    pc, items = 0, []
    for num, line in lines:
        if line.endswith(':'):
            symbols[line[:-1]] = pc
            continue
        op, _, rest = line.partition(' ')
        if op == 'org':
            pc = value(rest, num)
            continue
        if op in ('db', 'dw'):
            vals = rest.split(',')
            items.append((num, pc, op, vals))
            pc += len(vals) * (1 if op == 'db' else 2)
            continue
        for rx, proto, pos, _, _ in patterns:
            m = rx.match(line)
            if m:
                items.append((num, pc, (proto, pos), m.groupdict()))
                pc += len(proto)
                break
        else:
            sys.exit(f'line {num}: cannot assemble "{line}"')

    # pass 2: bytes
    out = bytearray(pc)
    for num, at, op, args in items:
        if op in ('db', 'dw'):
            width = 1 if op == 'db' else 2
            for k, tok in enumerate(args):
                v = value(tok.strip(), num)
                out[at + k * width:at + (k + 1) * width] = v.to_bytes(width, 'little')
            continue
        proto, pos = op
        b = bytearray(proto)
        for k, off in pos.items():
            tok = args[k]
            if k == 'd':
                v = int(tok[2:], 16) * (-1 if tok[0] == '-' else 1)
                b[off] = v & 0xFF
            elif k == 'n':
                b[off] = value(tok, num)
            elif k == 'e':
                rel = value(tok, num) - (at + len(b))
                if not -128 <= rel <= 127:
                    sys.exit(f'line {num}: relative jump out of range')
                b[off] = rel & 0xFF
            else:
                b[off:off + 2] = value(tok, num).to_bytes(2, 'little')
        out[at:at + len(b)] = b
    return bytes(out)


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    out = assemble(Path(sys.argv[1]).read_text(encoding='utf-8'))
    if '-o' in sys.argv:
        Path(sys.argv[sys.argv.index('-o') + 1]).write_bytes(out)
    if '--compare' in sys.argv:
        d = Path(sys.argv[sys.argv.index('--compare') + 1])
        rom = b''.join((d / f'cr{i}.bin').read_bytes() for i in range(1, 5))
        if out != rom:
            bad = next((i for i, (a, b) in enumerate(zip(out, rom)) if a != b),
                       min(len(out), len(rom)))
            sys.exit(f'MISMATCH: first difference at {bad:04X} '
                     f'(built {len(out)} bytes, ROM {len(rom)})')
        print(f'OK: rebuilt {len(out)} bytes identical to the ROM')


if __name__ == '__main__':
    main()
