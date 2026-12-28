# SPDX-License-Identifier: GPL-3.0-only
# The game's own code put into the room of the ready-made Wii program (base/room.cpp)
import re, struct, subprocess
MARK = b'LW uses these:01'
def uses(image, names, _=None):
    """where the program has what the game's code needs, and the room: from its own table"""
    k = image.find(MARK); assert k >= 0 and image.find(MARK, k + 1) < 0, 'the ready-made program is damaged'
    v = struct.unpack('>%dI' % (2 + len(names)), image[k + 16:k + 24 + 4 * len(names)])
    return v[0], v[1], dict(zip(names, v[2:]))
def names_of(uses_h): return re.findall(r'^X\((\w+)\)', open(uses_h, encoding='utf-8').read(), re.M)
def script(room, size, syms):
    return ''.join('%s = 0x%x;\n' % q for q in syms.items()) + '''ENTRY(kHead)
PHDRS { all PT_LOAD FLAGS(7); }
SECTIONS {
  . = 0x%x; room_ = .;
  .all : { KEEP(*(.head)) *(.text .text.*) . = ALIGN(32); *(.rodata .rodata.* .sdata2 .sdata2.*) . = ALIGN(16);
    start_ = .; KEEP(*(.init_array .init_array.*)) start_end_ = .; . = ALIGN(16); *(.data .data.* .sdata .sdata.*) . = ALIGN(32); *(.sbss .sbss.* .bss .bss.* COMMON) . = ALIGN(32); room_end_ = .; } :all
  /DISCARD/ : { *(.comment .note* .eh_frame* .gnu.attributes .debug*) }
}
ASSERT(room_end_ - room_ <= 0x%x, "the game's code is too big for its room")
''' % (room, size)
def flat(elf, room, size):
    """the program's bytes as they lie in memory"""
    assert elf[:6] == b'\x7fELF\x01\x02'; ph, = struct.unpack('>I', elf[28:32]); n, = struct.unpack('>H', elf[44:46]); out = bytearray(size)
    for i in range(n):
        t, off, va, _, fs, ms = struct.unpack('>6I', elf[ph + 32 * i:ph + 32 * i + 24])
        if t != 1 or not ms: continue
        assert room <= va and va + ms <= room + size; out[va - room:va - room + fs] = elf[off:off + fs]
    assert out[:8] == b'LWGAME01', 'the game was put together wrongly'
    return bytes(out)
def into_dol(dol, room, code):
    h = struct.unpack('>54I', dol[:216])
    for i in range(18):
        off, addr, n = h[i], h[18 + i], h[36 + i]
        if n and addr <= room and room + len(code) <= addr + n:
            k = off + room - addr; assert dol[k:k + 8] == b'LWROOM01', 'the ready-made program is damaged'
            return dol[:k] + code + dol[k + len(code):]
    raise AssertionError('no room in the ready-made program')
