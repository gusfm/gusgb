; 01 -- HELLO WORLD
;
; Draws two lines of text with a font built at assembly time. The font is
; written as one bit per pixel, one line per row, and a macro widens each row
; into the two bitplanes the hardware wants.
;
; Introduces: MACRO with \1-\9 arguments, REPT _NARG + SHIFT to walk a
; variable-length argument list, \@ for unique labels inside a macro, db with
; string literals, character literals, .local labels, pinned SECTIONs.
;
; gbas-flags: -t HELLO

INCLUDE "hardware.inc"

; Wait until the LCD is outside the visible area, the only time VRAM can
; safely be written while the LCD is on. \@ makes the label unique so the
; macro can be used more than once in the same scope.
MACRO WaitVBlank
.wait\@
    ldh a, [rLY]
    cp a, SCRN_Y
    jr c, .wait\@
ENDM

; One glyph, given as up to 8 rows of 1bpp pixels.
;
; A tile row is two bytes: one per bitplane. Writing the same byte to both
; planes gives color 3, so a 1bpp row becomes a solid two-tone row. REPT runs
; _NARG times -- the argument count at the moment REPT is reached -- and SHIFT
; drops \1 each pass, so the body walks the whole list.
MACRO Glyph
REPT _NARG
    db \1, \1
    SHIFT
ENDR
ENDM

DEF TILE_BLANK EQU 0 ; VRAM clears to zero, so tile 0 must be the blank one
DEF TILE_FIRST EQU 1 ; 'A' lives here, 'B' at TILE_FIRST + 1, and so on

SECTION "Header", ROM0[$100]
    nop
    jp EntryPoint
    ; The cartridge header lives in $0104-$014F; -g fills it in.
    ds $150 - @, 0

SECTION "Main", ROM0[$150]
EntryPoint:
    di

    WaitVBlank

    ; VRAM may only be written with the LCD off or during VBlank.
    xor a, a
    ldh [rLCDC], a

    ; Clear $8000-$9FFF. bit 7,h stays set until hl drops below $8000.
    ld hl, $9FFF
.clearVRAM
    ld [hl-], a
    bit 7, h
    jr nz, .clearVRAM

    ; Copy the font into tile block 0.
    ld hl, FontTiles
    ld de, _VRAM8000
    ld bc, FontTilesEnd - FontTiles
.copyFont
    ld a, [hl+]
    ld [de], a
    inc de
    dec bc
    ld a, b
    or a, c
    jr nz, .copyFont

    ; Draw both lines.
    ld hl, MsgTop
    ld de, _SCRN0 + SCRN_VX_B * 7 + 4
    call DrawString

    ld hl, MsgBottom
    ld de, _SCRN0 + SCRN_VX_B * 9 + 5
    call DrawString

    ; Darkest to lightest: 11 10 01 00.
    ld a, %11100100
    ldh [rBGP], a

    ld a, LCDCF_ON | LCDCF_BGON | LCDCF_BG8000
    ldh [rLCDC], a

.done
    halt
    jr .done

; hl = NUL-terminated string, de = tile map destination.
DrawString:
.next
    ld a, [hl+]
    or a, a
    ret z
    cp a, ' '
    jr z, .blank
    sub a, 'A'
    add a, TILE_FIRST
    jr .put
.blank
    ld a, TILE_BLANK
.put
    ld [de], a
    inc de
    jr .next

SECTION "Text", ROM0

MsgTop:
    db "HELLO WORLD", 0
MsgBottom:
    db "FROM GBAS", 0

SECTION "Font", ROM0[$1000]

FontTiles:
    ; Tile 0: blank, so an untouched tile map shows background.
    Glyph %00000000, %00000000, %00000000, %00000000, %00000000, %00000000, %00000000, %00000000
    Glyph %00111100, %01100110, %01100110, %01111110, %01100110, %01100110, %01100110, %00000000 ; A
    Glyph %01111100, %01100110, %01100110, %01111100, %01100110, %01100110, %01111100, %00000000 ; B
    Glyph %00111100, %01100110, %01100000, %01100000, %01100000, %01100110, %00111100, %00000000 ; C
    Glyph %01111000, %01101100, %01100110, %01100110, %01100110, %01101100, %01111000, %00000000 ; D
    Glyph %01111110, %01100000, %01100000, %01111100, %01100000, %01100000, %01111110, %00000000 ; E
    Glyph %01111110, %01100000, %01100000, %01111100, %01100000, %01100000, %01100000, %00000000 ; F
    Glyph %00111100, %01100110, %01100000, %01101110, %01100110, %01100110, %00111110, %00000000 ; G
    Glyph %01100110, %01100110, %01100110, %01111110, %01100110, %01100110, %01100110, %00000000 ; H
    Glyph %00111100, %00011000, %00011000, %00011000, %00011000, %00011000, %00111100, %00000000 ; I
    Glyph %00011110, %00001100, %00001100, %00001100, %00001100, %01101100, %00111000, %00000000 ; J
    Glyph %01100110, %01101100, %01111000, %01110000, %01111000, %01101100, %01100110, %00000000 ; K
    Glyph %01100000, %01100000, %01100000, %01100000, %01100000, %01100000, %01111110, %00000000 ; L
    Glyph %01100011, %01110111, %01111111, %01101011, %01100011, %01100011, %01100011, %00000000 ; M
    Glyph %01100110, %01110110, %01111110, %01111110, %01101110, %01100110, %01100110, %00000000 ; N
    Glyph %00111100, %01100110, %01100110, %01100110, %01100110, %01100110, %00111100, %00000000 ; O
    Glyph %01111100, %01100110, %01100110, %01111100, %01100000, %01100000, %01100000, %00000000 ; P
    Glyph %00111100, %01100110, %01100110, %01100110, %01101110, %01100011, %00111101, %00000000 ; Q
    Glyph %01111100, %01100110, %01100110, %01111100, %01111000, %01101100, %01100110, %00000000 ; R
    Glyph %00111100, %01100110, %01100000, %00111100, %00000110, %01100110, %00111100, %00000000 ; S
    Glyph %01111110, %00011000, %00011000, %00011000, %00011000, %00011000, %00011000, %00000000 ; T
    Glyph %01100110, %01100110, %01100110, %01100110, %01100110, %01100110, %00111100, %00000000 ; U
    Glyph %01100110, %01100110, %01100110, %01100110, %01100110, %00111100, %00011000, %00000000 ; V
    Glyph %01100011, %01100011, %01100011, %01101011, %01111111, %01110111, %01100011, %00000000 ; W
    Glyph %01100110, %01100110, %00111100, %00011000, %00111100, %01100110, %01100110, %00000000 ; X
    Glyph %01100110, %01100110, %01100110, %00111100, %00011000, %00011000, %00011000, %00000000 ; Y
    Glyph %01111110, %00000110, %00001100, %00011000, %00110000, %01100000, %01111110, %00000000 ; Z
FontTilesEnd:

; 27 tiles of 16 bytes: one blank plus the 26 letters. The section is pinned
; so both labels have an address at parse time and ASSERT can check this.
ASSERT FontTilesEnd - FontTiles == 27 * 16
