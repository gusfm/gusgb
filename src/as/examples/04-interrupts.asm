; 04 -- INTERRUPTS AND A SPLIT SCREEN
;
; Three interrupt handlers running at once. VBlank scrolls the top of the
; screen and cycles the palette once a second, an LYC compare interrupt pins
; the bottom half in place so the screen appears split, and the joypad
; interrupt moves the dividing line.
;
; Introduces: SECTIONs pinned on the interrupt vectors at $40, $48 and $60,
; @ arithmetic to pad a vector out to its full eight bytes, :: to export a
; label, and inc [hl].
;
; gbas-flags: -t SPLITSCRN

INCLUDE "hardware.inc"

DEF SHADE_COUNT   EQU 4
DEF FRAMES_PER_S  EQU 60
DEF SPLIT_START   EQU 72 ; the dividing scanline
DEF SPLIT_STEP    EQU 8
DEF SPLIT_MIN     EQU 16

; -----------------------------------------------------------------------------
; Interrupt vectors
;
; The CPU jumps to a fixed address per interrupt, and the vectors are eight
; bytes apart. A jp is three of those bytes; @ is the current address, so the
; remainder can be padded without counting by hand.
; -----------------------------------------------------------------------------

SECTION "VBlank vector", ROM0[$40]
    jp VBlankHandler
    ds 8 - (@ - $40), 0

SECTION "STAT vector", ROM0[$48]
    jp StatHandler
    ds 8 - (@ - $48), 0

SECTION "Joypad vector", ROM0[$60]
    jp JoypadHandler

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

    ; Vertical stripes, so horizontal scrolling is easy to see.
    ld hl, _SCRN0
    ld c, SCRN_VY_B
.mapRow
    ld b, SCRN_VX_B
    ld d, 0
.mapCol
    ld a, d
    and a, SHADE_COUNT - 1
    ld [hl+], a
    inc d
    dec b
    jr nz, .mapCol
    dec c
    jr nz, .mapRow

    xor a, a
    ld [wScrollTop], a
    ld [wFrameCounter], a
    ld [wPaletteIndex], a

    ld a, SPLIT_START
    ld [wSplitLine], a
    ldh [rLYC], a

    ld a, [Palettes]
    ldh [rBGP], a

    ; Raise a STAT interrupt whenever LY reaches LYC.
    ld a, STATF_LYC
    ldh [rSTAT], a

    ; Clear anything left pending, then take the three interrupts used here.
    xor a, a
    ldh [rIF], a
    ld a, IEF_VBLANK | IEF_STAT | IEF_JOYPAD
    ldh [rIE], a

    ld a, LCDCF_ON | LCDCF_BGON | LCDCF_BG8000
    ldh [rLCDC], a

    ei

.loop
    halt ; every visible change happens in a handler
    jr .loop

; -----------------------------------------------------------------------------
; Handlers
;
; :: exports a label. Nothing links against this ROM, but the syntax is part
; of the assembler and belongs in an example.
; -----------------------------------------------------------------------------

SECTION "Handlers", ROM0

; Scroll the top of the screen, and every FRAMES_PER_S frames move to the
; next palette.
VBlankHandler::
    push af
    push hl

    ld a, [wScrollTop]
    ldh [rSCX], a
    inc a
    ld [wScrollTop], a

    ld hl, wFrameCounter
    inc [hl]
    ld a, [hl]
    cp a, FRAMES_PER_S
    jr c, .done
    ld [hl], 0

    push bc
    ld a, [wPaletteIndex]
    inc a
    and a, SHADE_COUNT - 1
    ld [wPaletteIndex], a
    ld c, a
    ld b, 0
    ld hl, Palettes
    add hl, bc
    ld a, [hl]
    ldh [rBGP], a
    pop bc

.done
    pop hl
    pop af
    reti

; LY has reached LYC, so everything below this line draws unscrolled.
StatHandler::
    push af
    xor a, a
    ldh [rSCX], a
    pop af
    reti

; Move the dividing line down, wrapping at the bottom of the screen.
;
; gusgb raises this interrupt on both press and release, so one button press
; moves the line twice.
JoypadHandler::
    push af
    ld a, [wSplitLine]
    add a, SPLIT_STEP
    cp a, SCRN_Y
    jr c, .store
    ld a, SPLIT_MIN
.store
    ld [wSplitLine], a
    ldh [rLYC], a
    pop af
    reti

SECTION "Tiles", ROM0[$1000]

ShadeTiles:
    FOR shade, SHADE_COUNT
    REPT 8
    db (shade & 1) * $FF, ((shade >> 1) & 1) * $FF
    ENDR
    ENDR
ShadeTilesEnd:

ASSERT ShadeTilesEnd - ShadeTiles == SHADE_COUNT * 16

Palettes:
    db %11100100 ; darkest to lightest
    db %00011011 ; reversed
    db %11111000 ; high contrast
    db %01001110 ; muted
PalettesEnd:

ASSERT PalettesEnd - Palettes == SHADE_COUNT

SECTION "Vars", WRAM0

wScrollTop:
    ds 1
wFrameCounter:
    ds 1
wPaletteIndex:
    ds 1
wSplitLine:
    ds 1
