; 08 -- GENERAL PURPOSE DMA
;
; Diagonal colour bands that march across the screen. The tile map never
; changes; what moves is the tile data itself, and a whole new set of sixteen
; tiles is pushed into VRAM every few frames by the colour Game Boy's DMA
; controller rather than by a copy loop.
;
; Every animation step is generated at assembly time, so the ROM holds eight
; complete sets of tiles and the code only ever picks one and starts a
; transfer.
;
; gusgb implements the general purpose mode of this DMA, where the transfer
; happens in one burst, but not the mode that spreads it over HBlank, so the
; burst is started at the top of VBlank while VRAM is free.
;
; Introduces: rHDMA1-rHDMA5, the KEY1 speed switch and stop, IF/ELIF/ELSE
; picking between build variants, and DEF/REDEF assembly-time variables.
;
; gbas-flags: -C -t COLORDMA

INCLUDE "hardware.inc"

DEF FRAME_COUNT  EQU 8   ; animation steps, must be a power of two
DEF TILE_COUNT   EQU 16  ; tiles replaced per step
DEF FRAME_BYTES  EQU TILE_COUNT * 16
DEF ANIM_BLOCKS  EQU FRAME_BYTES / 16 ; the DMA counts 16-byte blocks

; How fast to run, and how often the bands step.
;   0 = normal speed
;   1 = double speed
;   2 = double speed, slower animation
DEF SPEED_MODE EQU 1

IF SPEED_MODE == 0
DEF FRAMES_PER_STEP EQU 4
DEF WANT_DOUBLE     EQU 0
ELIF SPEED_MODE == 1
DEF FRAMES_PER_STEP EQU 4
DEF WANT_DOUBLE     EQU 1
ELSE
DEF FRAMES_PER_STEP EQU 12
DEF WANT_DOUBLE     EQU 1
ENDC

MACRO RGB
    dw (\1) | ((\2) << 5) | ((\3) << 10)
ENDM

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

SECTION "Header", ROM0[$100]
    nop
    jp EntryPoint
    ds $150 - @, 0

SECTION "Main", ROM0[$150]
EntryPoint:
    di

IF WANT_DOUBLE
    ; Arm the speed switch, then stop: the CPU comes back out of it running
    ; at double speed, with the video and audio timing rescaled to match.
    ld a, KEY1F_PREPARE
    ldh [rKEY1], a
    stop
ENDC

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

    call LoadPalette

    ; The tile map is written once and then left alone.
    ld hl, TileMap
    ld de, _SCRN0
    ld bc, SCRN_VX_B * SCRN_VY_B
.copyMap
    ld a, [hl+]
    ld [de], a
    inc de
    dec bc
    ld a, b
    or a, c
    jr nz, .copyMap

    ; Put the first animation step in place before the LCD comes on.
    xor a, a
    ld [wFrame], a
    ld [wTick], a
    call UploadFrame

    ld a, LCDCF_ON | LCDCF_BGON | LCDCF_BG8000
    ldh [rLCDC], a

.loop
    WaitFrame

    ld hl, wTick
    inc [hl]
    ld a, [hl]
    cp a, FRAMES_PER_STEP
    jr c, .loop
    ld [hl], 0

    ld a, [wFrame]
    inc a
    and a, FRAME_COUNT - 1
    ld [wFrame], a

    ; VBlank has just begun, so VRAM is writable and the burst can run.
    call UploadFrame
    jr .loop

; Start a general purpose DMA of the current step's tiles into VRAM.
;
; The animation frames are page aligned and exactly 256 bytes each, so the
; step number is the whole of the source address's high byte.
UploadFrame:
    ld a, [wFrame]
    add a, HIGH(AnimFrames)
    ldh [rHDMA1], a
    xor a, a
    ldh [rHDMA2], a

    ld a, HIGH(_VRAM8000)
    ldh [rHDMA3], a
    ld a, LOW(_VRAM8000)
    ldh [rHDMA4], a

    ; Bit 7 clear selects the all-at-once mode; the low bits are one less
    ; than the number of 16-byte blocks to move.
    ld a, HDMA5F_MODE_GP | (ANIM_BLOCKS - 1)
    ldh [rHDMA5], a
    ret

LoadPalette:
    ld a, BCPSF_AUTOINC
    ldh [rBCPS], a
    ld hl, Palette
    ld b, PaletteEnd - Palette
.byte
    ld a, [hl+]
    ldh [rBCPD], a
    dec b
    jr nz, .byte
    ret

SECTION "Palette", ROM0[$1000]

Palette:
    RGB 2,  0,  8
    RGB 20, 4,  24
    RGB 31, 14, 10
    RGB 31, 30, 18
PaletteEnd:

ASSERT PaletteEnd - Palette == 4 * 2

SECTION "Tile map", ROM0[$1400]

; Each screen position gets one of the sixteen tiles, chosen so that equal
; values run along diagonals.
TileMap:
FOR y, SCRN_VY_B
    FOR x, SCRN_VX_B
    db (x + y) & (TILE_COUNT - 1)
    ENDR
ENDR
TileMapEnd:

ASSERT TileMapEnd - TileMap == SCRN_VX_B * SCRN_VY_B

; The DMA source has to start on a 16-byte boundary, and treating the step
; number as an address's high byte needs a page boundary, so this is pinned.
SECTION "Animation", ROM0[$2000]

; DEF with = introduces a symbol that may be changed later, unlike EQU.
; REDEF then does the changing. Here it just counts the frames as they are
; emitted, so the count can be checked against the constant above.
DEF emitted = 0

AnimFrames:
FOR f, FRAME_COUNT
    FOR t, TILE_COUNT
    ; Tile t in step f is a solid colour, and the colour walks with f, so the
    ; diagonals in the tile map turn into bands that slide across the screen.
    REPT 8
    db (((t + f) & 3) & 1) * $FF, ((((t + f) & 3) >> 1) & 1) * $FF
    ENDR
    ENDR
REDEF emitted = emitted + 1
ENDR
AnimFramesEnd:

ASSERT emitted == FRAME_COUNT
ASSERT AnimFramesEnd - AnimFrames == FRAME_COUNT * FRAME_BYTES
ASSERT LOW(AnimFrames) == 0, "the DMA source must be page aligned"

PRINTLN "08-cgb-dma: ", emitted, " steps of ", FRAME_BYTES, " bytes, ", ANIM_BLOCKS, " DMA blocks each"

SECTION "Vars", WRAM0

wFrame:
    ds 1
wTick:
    ds 1
