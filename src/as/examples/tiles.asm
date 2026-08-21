; Building data at assembly time with REPT, FOR and expressions.
;
;   gbas -i src/as/examples -g -o tiles.gb src/as/examples/tiles.asm

INCLUDE "hardware.inc"

DEF TILE_COUNT EQU 4

SECTION "Header", ROM0[$100]
    nop
    jp EntryPoint
    ds $150 - @, 0

SECTION "Main", ROM0[$150]
EntryPoint:
    di
    ld hl, TileData
    ld bc, TileDataEnd - TileData
.copy
    ld a, [hl+]
    dec bc
    ld a, b
    or a, c
    jr nz, .copy
.halted
    halt
    jr .halted

SECTION "Data", ROM0
TileData:
    ; Four tiles, each a solid shade. A tile is 16 bytes: 8 rows of two
    ; bitplanes, so each row contributes the low and high bit of the shade.
    FOR shade, TILE_COUNT
    REPT 8
    db (shade & 1) * $FF, ((shade >> 1) & 1) * $FF
    ENDR
    ENDR
TileDataEnd:

; A table of squares, computed by the assembler rather than by hand.
Squares:
    FOR n, 16
    db n * n
    ENDR

Greeting:
    db "HELLO WORLD", 0

SECTION "Vars", WRAM0
wFrameCounter:
    ds 1
wScratch:
    ds 16
