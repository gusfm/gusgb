; 03 -- SPRITES AND INPUT
;
; A player sprite you steer with the D-pad, three sprites bouncing around it,
; and a window along the bottom whose bar tracks the player's X position.
; Sprites reach OAM through a DMA routine that has to run from HRAM, because
; the rest of the bus is unavailable while the transfer is in flight.
;
; Introduces: an HRAM section holding a routine copied out of ROM, an OAM
; section naming the hardware sprite table, EQUS text substitution, IF/ELSE
; conditional assembly, and macros taking named arguments.
;
; gbas-flags: -t SPRITES

INCLUDE "hardware.inc"

DEF TILE_BLANK   EQU 0
DEF TILE_BG      EQU 1
DEF TILE_BAR_ON  EQU 2
DEF TILE_BAR_OFF EQU 3
DEF TILE_PLAYER  EQU 4
DEF TILE_BOUNCER EQU 5

DEF BOUNCER_COUNT EQU 3
DEF BAR_WIDTH     EQU SCRN_X_B ; the window is exactly as wide as the screen

; Sprite coordinates are offset: a sprite at OAMA_Y = 16, OAMA_X = 8 has its
; top-left pixel at the top-left of the screen.
DEF OAM_Y_OFS EQU 16
DEF OAM_X_OFS EQU 8

DEF MIN_X EQU OAM_X_OFS
DEF MAX_X EQU OAM_X_OFS + SCRN_X - 8
DEF MIN_Y EQU OAM_Y_OFS
DEF MAX_Y EQU OAM_Y_OFS + SCRN_Y - 8 - 8 ; leave room for the window row

; Set to 1 for 8x16 sprites. The tiles below only fill the top half, so the
; default is 8x8; this is here to show conditional assembly picking both a
; register value and a constant used by the movement code.
DEF USE_TALL_SPRITES EQU 0

IF USE_TALL_SPRITES
DEF OBJ_SIZE_FLAG EQU LCDCF_OBJ16
DEF SPRITE_H      EQU 16
ELSE
DEF OBJ_SIZE_FLAG EQU LCDCF_OBJ8
DEF SPRITE_H      EQU 8
ENDC

; EQUS substitutes text rather than a value, so a name can stand in for a
; register pair and not just for a number.
DEF cursor EQUS "hl"

MACRO WaitFrame
.leave\@
    ldh a, [rLY]
    cp a, SCRN_Y
    jr nc, .leave\@
.enter\@
    ldh a, [rLY]
    cp a, SCRN_Y
    jr c, .enter\@
ENDM

; Fill one shadow OAM slot from two WRAM variables.
;   \1 = slot, \2 = address holding Y, \3 = address holding X
MACRO SpriteFromVars
    ld a, [\2]
    ld [wShadowOAM + \1 * sizeof_OAM_ATTRS + OAMA_Y], a
    ld a, [\3]
    ld [wShadowOAM + \1 * sizeof_OAM_ATTRS + OAMA_X], a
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

    ; Tiles.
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

    call FillBackground
    call CopyDMARoutine

    ; Clear the shadow OAM, so the 36 unused sprites sit off-screen.
    ld hl, wShadowOAM
    ld bc, OAM_COUNT * sizeof_OAM_ATTRS
    xor a, a
.clearOAM
    ld [hl+], a
    dec bc
    ld a, b
    or a, c
    ld a, 0
    jr nz, .clearOAM

    call InitSprites

    ld a, %11100100
    ldh [rBGP], a
    ldh [rOBP0], a

    ; The window sits on the bottom row of the screen.
    ld a, SCRN_Y - 8
    ldh [rWY], a
    ld a, 7 ; WX is the window's left edge plus 7
    ldh [rWX], a

    ld a, LCDCF_ON | LCDCF_BGON | LCDCF_OBJON | LCDCF_BG8000 | LCDCF_WINON | LCDCF_WIN9C00 | OBJ_SIZE_FLAG
    ldh [rLCDC], a

.loop
    WaitFrame

    ; VBlank has just started, so the tile map and OAM are writable.
    call DrawBar
    call hOAMDMA

    call ReadJoypad
    call MovePlayer
    call MoveBouncers

    SpriteFromVars 0, wPlayerY, wPlayerX

    jr .loop

; -----------------------------------------------------------------------------
; Setup
; -----------------------------------------------------------------------------

; Fill the background map with texture and the window map with an empty bar.
FillBackground:
    ld hl, _SCRN0
    ld bc, SCRN_VX_B * SCRN_VY_B
    ld a, TILE_BG
.bg
    ld [hl+], a
    dec bc
    ld a, b
    or a, c
    ld a, TILE_BG
    jr nz, .bg

    ld hl, _SCRN1
    ld b, BAR_WIDTH
    ld a, TILE_BAR_OFF
.win
    ld [hl+], a
    dec b
    jr nz, .win
    ret

; The DMA routine cannot run from ROM: every bus except HRAM is busy while
; the transfer runs, so the CPU would fetch garbage. Copy it into HRAM once.
CopyDMARoutine:
    ld hl, OAMDMARoutine
    ld de, hOAMDMA
    ld b, OAMDMARoutineEnd - OAMDMARoutine
.copy
    ld a, [hl+]
    ld [de], a
    inc de
    dec b
    jr nz, .copy
    ret

InitSprites:
    ; The player starts in the middle.
    ld a, OAM_Y_OFS + 64
    ld [wPlayerY], a
    ld a, OAM_X_OFS + 76
    ld [wPlayerX], a
    ld a, TILE_PLAYER
    ld [wShadowOAM + 0 * sizeof_OAM_ATTRS + OAMA_TILEID], a
    xor a, a
    ld [wShadowOAM + 0 * sizeof_OAM_ATTRS + OAMA_FLAGS], a

    ; EQUS substitutes text, not a number, so the name stands in for a
    ; register pair here rather than for a value.
    ld cursor, wBouncers
    ld de, BouncerInit
    ld b, BOUNCER_COUNT
    ld c, 1 ; shadow OAM slot of the first bouncer
.next
    ; Copy y, x, dy, dx out of ROM into this bouncer's WRAM record.
    ld a, [de]
    ld [hl+], a
    inc de
    ld a, [de]
    ld [hl+], a
    inc de
    ld a, [de]
    ld [hl+], a
    inc de
    ld a, [de]
    ld [hl+], a
    inc de

    ; Tile and flags never change, so write them to the shadow OAM once.
    push hl
    ld h, HIGH(wShadowOAM)
    ld a, c
    add a, a
    add a, a
    ld l, a ; l = slot * 4, and the shadow OAM is page aligned
    inc l
    inc l
    ld [hl], TILE_BOUNCER
    inc l
    ld [hl], OAMF_PAL0
    pop hl

    inc c
    dec b
    jr nz, .next
    ret

; -----------------------------------------------------------------------------
; Per-frame work
; -----------------------------------------------------------------------------

; Read both joypad rows into wJoypad, 1 meaning pressed, laid out to match
; the PADF_* constants.
ReadJoypad:
    ld a, P1F_GET_DPAD
    ldh [rP1], a
    ldh a, [rP1]
    ldh a, [rP1] ; read twice to let the lines settle
    cpl
    and a, $0F
    swap a ; the D-pad occupies the high nibble
    ld b, a

    ld a, P1F_GET_BTN
    ldh [rP1], a
    ldh a, [rP1]
    ldh a, [rP1]
    cpl
    and a, $0F
    or a, b
    ld [wJoypad], a

    ld a, P1F_GET_NONE
    ldh [rP1], a
    ret

MovePlayer:
    ld a, [wJoypad]
    ld b, a

    bit 4, b ; PADF_RIGHT
    jr z, .noRight
    ld a, [wPlayerX]
    cp a, MAX_X
    jr nc, .noRight
    inc a
    ld [wPlayerX], a
.noRight
    bit 5, b ; PADF_LEFT
    jr z, .noLeft
    ld a, [wPlayerX]
    cp a, MIN_X + 1
    jr c, .noLeft
    dec a
    ld [wPlayerX], a
.noLeft
    bit 6, b ; PADF_UP
    jr z, .noUp
    ld a, [wPlayerY]
    cp a, MIN_Y + 1
    jr c, .noUp
    dec a
    ld [wPlayerY], a
.noUp
    bit 7, b ; PADF_DOWN
    jr z, .noDown
    ld a, [wPlayerY]
    cp a, MAX_Y
    jr nc, .noDown
    inc a
    ld [wPlayerY], a
.noDown
    ret

; Advance each bouncer and reflect it off the edges of the play area.
MoveBouncers:
    ld hl, wBouncers
    ld c, 1 ; shadow OAM slot
    ld b, BOUNCER_COUNT
.next
    ; y += dy, flipping dy at the top and bottom.
    ld a, [hl] ; y
    ld e, a
    inc hl
    inc hl
    ld a, [hl] ; dy
    add a, e
    cp a, MIN_Y
    jr c, .flipY
    cp a, MAX_Y
    jr nc, .flipY
    jr .storeY
.flipY
    ld a, [hl]
    cpl
    inc a ; negate dy
    ld [hl], a
    ld a, e ; leave y where it was this frame
.storeY
    dec hl
    dec hl
    ld [hl], a
    ld d, a ; keep y for the shadow OAM write

    ; x += dx, flipping dx at the left and right.
    inc hl
    ld a, [hl] ; x
    ld e, a
    inc hl
    inc hl
    ld a, [hl] ; dx
    add a, e
    cp a, MIN_X
    jr c, .flipX
    cp a, MAX_X
    jr nc, .flipX
    jr .storeX
.flipX
    ld a, [hl]
    cpl
    inc a
    ld [hl], a
    ld a, e
.storeX
    dec hl
    dec hl
    ld [hl], a ; hl is back at x
    ld e, a
    inc hl
    inc hl
    inc hl ; hl now points at the next record

    ; Write y and x into this bouncer's shadow OAM slot.
    push hl
    ld h, HIGH(wShadowOAM)
    ld a, c
    add a, a
    add a, a
    ld l, a
    ld [hl], d ; OAMA_Y
    inc l
    ld [hl], e ; OAMA_X
    pop hl

    inc c
    dec b
    jr nz, .next
    ret

; Fill the window row proportionally to the player's X position.
DrawBar:
    ld a, [wPlayerX]
    sub a, OAM_X_OFS
    srl a
    srl a
    srl a ; pixels to tiles
    inc a
    ld b, a ; number of filled tiles
    ld hl, _SCRN1
    ld c, BAR_WIDTH
.tile
    ld a, b
    or a, a
    jr z, .empty ; the bar has run out, so the rest of the row is background
    dec b
    ld a, TILE_BAR_ON
    jr .put
.empty
    ld a, TILE_BAR_OFF
.put
    ld [hl+], a
    dec c
    jr nz, .tile
    ret

; -----------------------------------------------------------------------------
; The DMA routine, and the HRAM it is copied into
; -----------------------------------------------------------------------------

SECTION "DMA routine", ROM0[$700]

OAMDMARoutine:
    ld a, HIGH(wShadowOAM)
    ldh [rDMA], a
    ld a, OAM_COUNT
.wait
    dec a
    jr nz, .wait ; the transfer takes 160 machine cycles
    ret
OAMDMARoutineEnd:

SECTION "HRAM DMA", HRAM[$FF80]

; ds needs a length it can work out while parsing, which is why the routine
; above lives in a section with a fixed address.
hOAMDMA:
    ds OAMDMARoutineEnd - OAMDMARoutine

; -----------------------------------------------------------------------------
; Data
; -----------------------------------------------------------------------------

SECTION "Sprite init", ROM0[$800]

BouncerInit:
    ; y, x, dy, dx
    db OAM_Y_OFS + 24, OAM_X_OFS + 16,  1,  2
    db OAM_Y_OFS + 60, OAM_X_OFS + 120, 2, -1
    db OAM_Y_OFS + 96, OAM_X_OFS + 64, -1, -2
BouncerInitEnd:

SECTION "Tiles", ROM0[$1000]

Tiles:
    ; 0: blank
    REPT 8
    db %00000000, %00000000
    ENDR
    ; 1: background texture, a light dither
    REPT 4
    db %10101010, %00000000
    db %01010101, %00000000
    ENDR
    ; 2: bar filled
    REPT 8
    db %11111111, %11111111
    ENDR
    ; 3: bar empty
    REPT 8
    db %11111111, %00000000
    ENDR
    ; 4: player, a dark ball with a lighter core
    db %00111100, %00111100
    db %01111110, %01111110
    db %01111110, %01100110
    db %11111111, %11100111
    db %11111111, %11100111
    db %01111110, %01100110
    db %01111110, %01111110
    db %00111100, %00111100
    ; 5: bouncer, a solid diamond
    db %00011000, %00011000
    db %00111100, %00111100
    db %01111110, %01111110
    db %11111111, %11111111
    db %11111111, %11111111
    db %01111110, %01111110
    db %00111100, %00111100
    db %00011000, %00011000
TilesEnd:

ASSERT TilesEnd - Tiles == 6 * 16
ASSERT BouncerInitEnd - BouncerInit == BOUNCER_COUNT * 4

; -----------------------------------------------------------------------------
; RAM
; -----------------------------------------------------------------------------

; OAM DMA copies from a whole page, so the shadow copy has to start on a page
; boundary. There is no ALIGN, so the section is pinned instead.
SECTION "Shadow OAM", WRAM0[$C000]

wShadowOAM:
    ds OAM_COUNT * sizeof_OAM_ATTRS

SECTION "Vars", WRAM0

wJoypad:
    ds 1
wPlayerY:
    ds 1
wPlayerX:
    ds 1
; Four bytes per bouncer: y, x, dy, dx.
wBouncers:
    ds BOUNCER_COUNT * 4

; Naming the hardware sprite table, so the section type gets exercised and the
; shadow copy's size can be checked against the real thing.
SECTION "OAM", OAM[$FE00]

sOAM:
    ds OAM_COUNT * sizeof_OAM_ATTRS

ASSERT sOAM == _OAMRAM
