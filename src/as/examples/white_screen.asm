; Turn the LCD off, clear VRAM, turn it back on: a white screen.
;
;   gbas -i src/as/examples -g -o white_screen.gb src/as/examples/white_screen.asm

INCLUDE "hardware.inc"

; Wait until the LCD is outside the visible area, which is the only time
; VRAM can safely be written.
MACRO WaitVBlank
.wait\@
    ldh a, [rLY]
    cp SCRN_Y
    jr c, .wait\@
ENDM

SECTION "Header", ROM0[$100]
    nop
    jp EntryPoint
    ; The cartridge header lives in $0104-$014F; -g fills it in.
    ds $150 - @, 0

SECTION "Main", ROM0[$150]
EntryPoint:
    di
    WaitVBlank

    ; The LCD must be off before VRAM is written.
    xor a, a
    ldh [rLCDC], a

    ; Clear $8000-$9FFF. bit 7,h stays set until hl drops below $8000.
    ld hl, $9FFF
.clearVRAM
    ld [hl-], a
    bit 7, h
    jr nz, .clearVRAM

    ; An all-white palette, so the cleared screen shows as blank.
    ld a, %00000000
    ldh [rBGP], a

    ld a, LCDCF_ON | LCDCF_BGON | LCDCF_BG8000
    ldh [rLCDC], a

.halted
    halt
    jr .halted
