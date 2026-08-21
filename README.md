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
a message), `CHARMAP`, `LOAD`, `UNION`, and anonymous labels. Output is
always a 32KB ROM0-only image.

See `src/as/examples/` for working programs:

```
gbas -i src/as/examples -g -o white_screen.gb src/as/examples/white_screen.asm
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

Three test suites: `cart_test` (cartridge/MBC3), `cpu_test` (CPU instructions),
and `as_test` (the assembler: lexer, expressions, instruction encoding,
sections and macros).

## License

MIT
