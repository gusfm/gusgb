; 02 -- SCROLLING STRIPES
;
; Builds a full 32x32 tile map at assembly time and scrolls it diagonally,
; one pixel per frame. Nothing is computed at run time except the two scroll
; registers.
;
; Introduces: nested FOR loops, {d:sym} interpolation to generate one label
; per map row, a dw pointer table over those labels, HIGH()/LOW(), WRAM0
; variables, ASSERT on generated data.
;
; gbas-flags: -t SCROLL

INCLUDE "hardware.inc"

DEF SHADE_COUNT EQU 4 ; four solid tiles, one per shade

; Wait for the start of the next VBlank: first let the current one finish,
; then wait for the LCD to reach the bottom of the visible area again. That
; makes the body below run exactly once per frame.
MACRO WaitFrame
.leave\@
    ldh a, [rLY]
    cp a, SCRN_Y
    jr nc, .leave\@ ; still in VBlank
.enter\@
    ldh a, [rLY]
    cp a, SCRN_Y
    jr c, .enter\@ ; not there yet
ENDM

SECTION "Header", ROM0[$100]
    nop
    jp EntryPoint
    ds $150 - @, 0

SECTION "Main", ROM0[$150]
EntryPoint:
    di

.waitBlank
    ldh a, [rLY]
    cp a, SCRN_Y
    jr c, .waitBlank

    xor a, a
    ldh [rLCDC], a

    ld hl, $9FFF
.clearVRAM
    ld [hl-], a
    bit 7, h
    jr nz, .clearVRAM

    ; Tile data.
    ld hl, ShadeTiles
    ld de, _VRAM8000
    ld bc, ShadeTilesEnd - ShadeTiles
.copyTiles
    ld a, [hl+]
    ld [de], a
    inc de
    dec bc
    ld a, b
    or a, c
    jr nz, .copyTiles

    call CopyMap

    xor a, a
    ld [wScrollX], a
    ld [wScrollY], a

    ld a, %11100100
    ldh [rBGP], a

    ld a, LCDCF_ON | LCDCF_BGON | LCDCF_BG8000
    ldh [rLCDC], a

.loop
    WaitFrame

    ld a, [wScrollX]
    inc a
    ld [wScrollX], a
    ldh [rSCX], a

    ; Scroll vertically at half the horizontal rate, so the stripes travel
    ; at an angle rather than straight along their own axis.
    ld a, [wScrollY]
    inc a
    ld [wScrollY], a
    srl a ; shifts in a zero, so this is a plain halving
    ldh [rSCY], a

    jr .loop

; Walk the row pointer table and copy each row into the tile map.
CopyMap:
    ld hl, MapRowTable
    ld de, _SCRN0
    ld c, SCRN_VY_B
.row
    ; Load the row address out of the table into bc, keeping hl on the table.
    ld a, [hl+]
    ld b, a
    ld a, [hl+]
    push hl
    ld h, a
    ld l, b ; hl = MapRow<n>
    ld b, SCRN_VX_B
.byte
    ld a, [hl+]
    ld [de], a
    inc de
    dec b
    jr nz, .byte
    pop hl
    dec c
    jr nz, .row
    ret

SECTION "Vars", WRAM0

wScrollX:
    ds 1
wScrollY:
    ds 1

SECTION "Tiles", ROM0[$1000]

ShadeTiles:
    ; A tile is 16 bytes: 8 rows of two bitplanes. A solid shade sets every
    ; pixel in the row, so each row is the shade's low bit then its high bit,
    ; each expanded to a full byte.
    FOR shade, SHADE_COUNT
    REPT 8
    db (shade & 1) * $FF, ((shade >> 1) & 1) * $FF
    ENDR
    ENDR
ShadeTilesEnd:

ASSERT ShadeTilesEnd - ShadeTiles == SHADE_COUNT * 16

SECTION "Map", ROM0[$1100]

; One label per row, named MapRow0 through MapRow31. The interpolation
; {d:y} pastes the loop counter straight into the label name.
FOR y, SCRN_VY_B
MapRow{d:y}:
    FOR x, SCRN_VX_B
    db ((x + y) >> 1) & (SHADE_COUNT - 1)
    ENDR
ENDR
MapEnd:

ASSERT MapEnd - MapRow0 == SCRN_VX_B * SCRN_VY_B

SECTION "MapRows", ROM0[$1500]

MapRowTable:
    FOR y, SCRN_VY_B
    dw MapRow{d:y}
    ENDR
MapRowTableEnd:

; The copy loop walks this table with inc hl, which would wrap at a page
; boundary rather than carrying into h.
ASSERT HIGH(MapRowTable) == HIGH(MapRowTableEnd - 1), "the row table must not cross a page"
