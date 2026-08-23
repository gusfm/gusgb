# gusgb

A Game Boy and Game Boy Color emulator written in C, using SDL2 for video, audio, and input. Includes `gbas`, a Game Boy assembler, and an `objdump` ROM disassembler.

## Dependencies

- SDL2
- SDL2_ttf (only required when building with the debugger)
- CMake (or GNU Make)

## Building

### CMake (recommended)

```
mkdir -p build
cd build
cmake ..
make
```

This produces three executables: `gusgb`, `gbas`, and `objdump`.

### Make (alternative)

```
make
```

Optional build flags:

| Flag | Effect |
|------|--------|
| `DEBUGGER=y` | Enable visual debugger (tile/BG map/palette viewers). Requires SDL2_ttf. |
| `CPU_DEBUG=y` | Enable CPU trace logging. |

Example: `make DEBUGGER=y`

## Usage

### Emulator

```
gusgb [options] <romfile>
```

| Option | Description |
|--------|-------------|
| `-s <scale>` | Scale video output (1-10, default 4) |
| `-f` | Start in fullscreen mode |
| `-c` | Print keyboard controls |
| `-h` | Print help |

#### Controls

| Key | Action |
|-----|--------|
| Arrow keys | D-pad |
| A | A button |
| S | B button |
| Enter | Start |
| Left Shift | Select |
| Alt + Enter | Toggle fullscreen |
| P | Pause (debugger builds only) |
| O | Dump CPU state (debugger builds only) |
| Esc / Q | Quit |

### Assembler

```
gbas [options] -o <output.gb> <input.asm>
```

| Option | Description |
|--------|-------------|
| `-o <file>` | Write the assembled 32KB ROM to `<file>` |
| `-i <dir>` | Add `<dir>` to the `INCLUDE` search path (repeatable) |
| `-g` | Fix the cartridge header: Nintendo logo, size bytes, both checksums |
| `-t <title>` | ROM title, up to 15 characters (implies `-g`) |
| `-C` | Mark the ROM as Game Boy Color (implies `-g`) |
| `-h` | Print help |

`gbas` accepts [RGBDS](https://rgbds.gbdev.io/) syntax, which is what most
Game Boy assembly on the web is written in:

```rgbasm
INCLUDE "hardware.inc"

MACRO WaitVBlank
.wait\@
    ldh a, [rLY]
    cp SCRN_Y
    jr c, .wait\@
ENDM

SECTION "Header", ROM0[$100]
    nop
    jp EntryPoint
    ds $150 - @, 0

SECTION "Main", ROM0[$150]
EntryPoint:
    di
    WaitVBlank
    ld hl, $9FFF
.clearVRAM
    ld [hl-], a
    bit 7, h
    jr nz, .clearVRAM
    halt
```

Supported:

- **Instructions** — the full LR35902 set, `[hl]` for indirection with `( )`
  reserved for grouping, `ldh`, `[hl+]`/`[hl-]`/`[hli]`/`[hld]`.
  Mnemonics are case-insensitive; symbols are case-sensitive.
- **Numbers** — `$FF`, `0xFF`, `%1010`, `0b1010`, `&17`, `123`, `'a'`, with
  `_` as a digit separator.
- **Expressions** — `+ - * / %`, `<< >>`, `& | ^ ~`, `== != < > <= >=`,
  `&& || !`, and `HIGH()`, `LOW()`, `BANK()`, `DEF()`. `@` is the current
  address.
- **Labels** — global, `::` to export, and `.local` labels scoped to the
  preceding global label.
- **Sections** — `SECTION "name", ROM0[addr]` or floating. RAM sections
  (`VRAM`, `SRAM`, `WRAM0`, `WRAMX`, `OAM`, `HRAM`) allocate addresses
  without emitting bytes.
- **Data** — `db`, `dw`, `dl`, `ds`, `INCBIN`.
- **Symbols** — `DEF x EQU n` (constant), `DEF x = n` and `REDEF` (
  redefinable), `EQUS` (string).
- **Macros** — `MACRO`/`ENDM`, `\1`-`\9`, `\@`, `_NARG`, `SHIFT`.
- **Repetition** — `REPT`/`ENDR`, `FOR var, [start,] stop[, step]`/`ENDR`.
- **Conditionals** — `IF`/`ELIF`/`ELSE`/`ENDC`.
- **Interpolation** — `{sym}`, `{d:sym}`, `{x:sym}`.
- **Diagnostics** — `PRINT`, `PRINTLN`, `WARN`, `FAIL`, `ASSERT`.

Not supported yet: ROM banking (`ROMX` and non-zero `BANK` are rejected with
a message), `ALIGN` (as a directive and as a section attribute), `CHARMAP`,
`LOAD`, `UNION`, `PUSHS`/`POPS`, `OPT`, `RSSET`/`RB`/`RW`, `PURGE`,
`SIZEOF`/`STARTOF`, the string functions (`STRLEN`, `STRCAT`, ...), and
anonymous labels. Output is always a 32KB ROM0-only image.

Two consequences worth knowing when writing code for it: a global label needs
a trailing colon, and nothing is expanded inside a string literal, so
`PRINTLN "n is ", N` works where `PRINTLN "n is {N}"` prints the braces.

### Examples

`src/as/examples/` holds a ladder of programs, each one drawing something and
each one using more of the assembler than the last. They share
`hardware.inc`, a set of register definitions in the style of gbdev's file.

| Example | On screen | Assembler features it adds |
|---------|-----------|----------------------------|
| `01-hello.asm` | Two lines of text in a built-in font | `MACRO` arguments, `REPT _NARG` with `SHIFT`, `\@`, `db` strings |
| `02-scroll.asm` | Diagonally scrolling stripes | nested `FOR`, `{d:sym}` in label names, `dw` pointer table, `HIGH()` |
| `03-sprites.asm` | Sprites you steer with the D-pad, window status bar | `HRAM` and `OAM` sections, OAM DMA, `EQUS`, `IF`/`ELSE` |
| `04-interrupts.asm` | Split screen, scrolling top, cycling palette | sections pinned on the `$40`/`$48`/`$60` vectors, `@` arithmetic, `::` |
| `05-sound.asm` | Four-channel tune with a bar tracking the note | note periods computed with `/`, `dl`, `INCBIN`, `PRINTLN`, `ASSERT` |
| `06-cgb-palettes.asm` | Colour bands and eight sprite palettes | `-C`, an `RGB` macro, `FOR`-generated palettes |
| `07-cgb-attributes.asm` | Scrolling colour mosaic, mirrored per quadrant | VRAM bank switching, comparison operators inside data |
| `08-cgb-dma.asm` | Colour bands animated by DMA, at double speed | `IF`/`ELIF`/`ELSE`, `DEF x =` and `REDEF` |

Build one by hand:

```
gbas -i src/as/examples -t HELLO -o 01-hello.gb src/as/examples/01-hello.asm
gusgb 01-hello.gb
```

The colour ones need `-C`, which sets the header byte that puts the emulator
in Game Boy Color mode:

```
gbas -i src/as/examples -C -t MOSAIC -o 07.gb src/as/examples/07-cgb-attributes.asm
```

Or build all of them at once into `build/examples/`:

```
cd build && make examples
```

### ROM disassembler

```
objdump <romfile> [output.asm]
```

Disassembles a ROM into RGBDS assembly (default `out.asm`), pinned at
`$0000` with a `SECTION` so it reassembles to the same addresses. The
cartridge header at `$0104-$014F` comes out as `db` data, and `jr` targets
are written as addresses rather than displacements, so the output round-trips:

```
objdump game.gb game.asm
gbas -o rebuilt.gb game.asm
cmp game.gb rebuilt.gb
```

`test/test_roundtrip.sh` automates that check over a set of ROMs:

```
./test/test_roundtrip.sh build/gbas build/objdump roms/*.gb
```

Disassembly is linear, so bytes that are graphics or tables are decoded as
though they were instructions. They still reassemble to the same bytes; they
just do not mean anything as code.

## Tests

```
cd build
cmake ..
make
ctest
```

Four test suites: `cart_test` (cartridge/MBC3), `cpu_test` (CPU instructions),
`as_test` (the assembler: lexer, expressions, instruction encoding, sections
and macros), and `examples_test`, which assembles every program in
`src/as/examples/` and then round-trips each resulting ROM through `objdump`
and back, so the examples double as the corpus for the check below.

## License

MIT
