; 06 -- GAME BOY COLOR PALETTES
;
; The first colour example. Four vertical bands show the four entries of
; background palette 0, and a row of eight sprites below them shows eight
; different sprite palettes at once, because a sprite picks its palette
; straight out of its OAM entry.
;
; All eight background palettes are loaded even though only palette 0 is
; visible here; choosing a background palette per tile needs the attribute
; map, which is what 07-cgb-attributes.asm does with them.
;
; Colours are 15-bit: five bits each of red, green and blue, packed low to
; high into one 16-bit word.
;
; Introduces: the -C flag, an RGB macro packing a colour word, BCPS/BCPD and
; OCPS/OCPD palette uploads, and FOR generating palette entries.
;
; gbas-flags: -C -t COLORBARS

INCLUDE "hardware.inc"

DEF TILE_BAND    EQU 0 ; four tiles, one per background colour index
DEF TILE_SPRITE  EQU 4
DEF BAND_WIDTH   EQU 5 ; 4 bands of 5 tiles fills the 20-tile screen
DEF SPRITE_COUNT EQU 8
DEF SPRITE_Y     EQU 16 + 96
DEF SPRITE_X     EQU 8 + 12

; One colour, as three 5-bit channels.
;   \1 = red, \2 = green, \3 = blue, each 0-31
MACRO RGB
    dw (\1) | ((\2) << 5) | ((\3) << 10)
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

    ld hl, Tiles
    ld de, _VRAM8000
    ld bc, TilesEnd - Tiles
.copyTiles
    ld a, [hl+]
    ld [de], a
    inc de
    dec bc
    ld a, b
    or a, c
    jr nz, .copyTiles

    call LoadPalettes
    call FillBands
    call PlaceSprites

    ld a, LCDCF_ON | LCDCF_BGON | LCDCF_OBJON | LCDCF_BG8000
    ldh [rLCDC], a

.done
    halt
    jr .done

; A colour Game Boy starts with every palette entry black, so nothing is
; visible until these are written.
LoadPalettes:
    ; Setting bit 7 of the index register advances it after every write, so
    ; the whole block goes out through one port.
    ld a, BCPSF_AUTOINC
    ldh [rBCPS], a
    ld hl, BGPalettes
    ld b, BGPalettesEnd - BGPalettes
.bg
    ld a, [hl+]
    ldh [rBCPD], a
    dec b
    jr nz, .bg

    ld a, OCPSF_AUTOINC
    ldh [rOCPS], a
    ld hl, OBJPalettes
    ld b, OBJPalettesEnd - OBJPalettes
.obj
    ld a, [hl+]
    ldh [rOCPD], a
    dec b
    jr nz, .obj
    ret

; Four vertical bands, one per entry of background palette 0.
FillBands:
    ld hl, _SCRN0
    ld c, SCRN_VY_B
.row
    ld b, SCRN_VX_B
    ld d, 0 ; column
    ld e, TILE_BAND
.col
    ld a, e
    ld [hl+], a

    ; Move to the next band every BAND_WIDTH columns.
    inc d
    ld a, d
    cp a, BAND_WIDTH
    jr nz, .sameBand
    ld d, 0
    inc e
.sameBand
    dec b
    jr nz, .col
    dec c
    jr nz, .row
    ret

; Eight sprites in a row, each one asking for a different palette. On a
; colour Game Boy the low three bits of the attribute byte are the palette
; number; bit 3 selects the VRAM bank the tile comes from, so it stays clear.
PlaceSprites:
    ld hl, _OAMRAM
    ld c, 0 ; palette number
.next
    ld a, SPRITE_Y
    ld [hl+], a
    ld a, c
    add a, a
    add a, a
    add a, a
    add a, a ; 16 pixels apart
    add a, SPRITE_X
    ld [hl+], a
    ld a, TILE_SPRITE
    ld [hl+], a
    ld a, c ; attribute byte: palette c, bank 0, no flips
    ld [hl+], a

    inc c
    ld a, c
    cp a, SPRITE_COUNT
    jr nz, .next
    ret

SECTION "Tiles", ROM0[$1000]

Tiles:
    ; Tiles 0-3: solid, one per colour index. The two bitplanes together give
    ; the index, so each row is the low bit then the high bit of the index.
    FOR idx, 4
    REPT 8
    db (idx & 1) * $FF, ((idx >> 1) & 1) * $FF
    ENDR
    ENDR
    ; Tile 4: the sprite, colour 3 outline around a colour 1 body. Colour 0
    ; is transparent for sprites, so the corners drop out.
    db %00111100, %00111100
    db %01111110, %01000010
    db %11111111, %10000001
    db %11111111, %10000001
    db %11111111, %10000001
    db %11111111, %10000001
    db %01111110, %01000010
    db %00111100, %00111100
TilesEnd:

ASSERT TilesEnd - Tiles == 5 * 16

SECTION "Palettes", ROM0[$1100]

; Eight background palettes of four colours each. Only palette 0 shows on
; screen in this example.
BGPalettes:
    ; 0: the blue ramp the bands are drawn in
    RGB 2,  2,  8
    RGB 8,  12, 24
    RGB 16, 22, 30
    RGB 31, 31, 31
    ; 1: warm
    RGB 6,  1,  1
    RGB 20, 6,  2
    RGB 29, 17, 4
    RGB 31, 29, 20
    ; 2: green
    RGB 1,  6,  2
    RGB 4,  18, 6
    RGB 14, 27, 12
    RGB 28, 31, 24
    ; 3: monochrome
    RGB 0,  0,  0
    RGB 10, 10, 10
    RGB 21, 21, 21
    RGB 31, 31, 31
    ; 4-7: generated, each one a ramp towards a different corner of the cube.
    FOR p, 4
    RGB 0, 0, 0
    RGB 10 + p * 5, 6, 20 - p * 4
    RGB 18 + p * 3, 14 + p * 2, 26 - p * 5
    RGB 31, 31 - p * 2, 31 - p * 6
    ENDR
BGPalettesEnd:

ASSERT BGPalettesEnd - BGPalettes == 8 * 4 * 2, "eight palettes of four colours"

; Eight sprite palettes. Entry 0 is never drawn, so only the last three of
; each matter.
OBJPalettes:
    ; 0: red
    RGB 0,  0,  0
    RGB 31, 6 , 6 
    RGB 31, 18, 18
    RGB 20, 0 , 0 
    ; 1: orange
    RGB 0,  0,  0
    RGB 31, 17, 4 
    RGB 31, 25, 14
    RGB 20, 9 , 0 
    ; 2: yellow
    RGB 0,  0,  0
    RGB 31, 31, 8 
    RGB 31, 31, 20
    RGB 20, 20, 0 
    ; 3: green
    RGB 0,  0,  0
    RGB 8 , 28, 8 
    RGB 18, 31, 18
    RGB 0 , 17, 0 
    ; 4: cyan
    RGB 0,  0,  0
    RGB 6 , 28, 28
    RGB 18, 31, 31
    RGB 0 , 17, 17
    ; 5: blue
    RGB 0,  0,  0
    RGB 8 , 12, 31
    RGB 18, 21, 31
    RGB 0 , 4 , 20
    ; 6: purple
    RGB 0,  0,  0
    RGB 18, 8 , 31
    RGB 24, 18, 31
    RGB 9 , 0 , 20
    ; 7: magenta
    RGB 0,  0,  0
    RGB 31, 8 , 28
    RGB 31, 18, 31
    RGB 20, 0 , 17
OBJPalettesEnd:

ASSERT OBJPalettesEnd - OBJPalettes == SPRITE_COUNT * 4 * 2
