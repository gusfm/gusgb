; 05 -- FOUR CHANNELS OF SOUND
;
; A short looping tune: melody and harmony on the two square channels, a bass
; drone on the wave channel, and a noise hit every fourth note. A bar across
; the middle of the screen tracks the note currently playing, and the palette
; changes with it, so the ROM is doing something visible as well as audible.
;
; Note periods are worked out by the assembler from frequencies in Hz, so the
; table below is written the way the notes are named rather than as magic
; numbers.
;
; Introduces: a macro computing a value with /, dw and dl data, INCBIN of a
; binary asset, and PRINT/PRINTLN reporting at assembly time.
;
; gbas-flags: -t SOUND

INCLUDE "hardware.inc"

DEF TILE_BLANK  EQU 0
DEF TILE_BAR_ON EQU 1
DEF TILE_BAR_OFF EQU 2

DEF NOTE_COUNT  EQU 13 ; one chromatic octave, C4 through C5
DEF NOTE_FRAMES EQU 14 ; how long each note is held
DEF BAR_ROW     EQU 8
DEF BAR_WIDTH   EQU SCRN_X_B
DEF REST        EQU $FF

; The square and wave channels count a period rather than a frequency:
;
;   period = 2048 - (131072 / frequency)
;
; so the value is computed here rather than written out by hand.
;   \1 = frequency in Hz
MACRO NotePeriod
    dw 2048 - (131072 / (\1))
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

    ; Blank background with one empty bar across the middle.
    ld hl, _SCRN0
    ld bc, SCRN_VX_B * SCRN_VY_B
    xor a, a
.clearMap
    ld [hl+], a
    dec bc
    ld a, b
    or a, c
    xor a, a
    jr nz, .clearMap

    call InitAudio

    ld a, [Palettes]
    ldh [rBGP], a

    ; Start at the first note on the next frame.
    xor a, a
    ld [wSongPos], a
    ld a, 1
    ld [wNoteTimer], a

    ld a, LCDCF_ON | LCDCF_BGON | LCDCF_BG8000
    ldh [rLCDC], a

.loop
    WaitFrame

    ld hl, wNoteTimer
    dec [hl]
    jr nz, .loop

    call NextNote
    jr .loop

; -----------------------------------------------------------------------------
; Audio
; -----------------------------------------------------------------------------

; Bring the APU up. Nothing else takes effect until NR52 turns it on, and the
; master volume starts at zero, so NR50 and NR51 have to be set too or the
; output stays silent.
InitAudio:
    ld a, $80 ; audio on
    ldh [rNR52], a
    ld a, $77 ; full volume, both sides
    ldh [rNR50], a
    ld a, $FF ; every channel to both sides
    ldh [rNR51], a

    ; Channel 1: melody.
    xor a, a
    ldh [rNR10], a ; no frequency sweep
    ld a, AUDLEN_DUTY_50
    ldh [rNR11], a
    ld a, $B7 ; volume 11, fading down
    ldh [rNR12], a

    ; Channel 2: harmony, quieter.
    ld a, AUDLEN_DUTY_25
    ldh [rNR21], a
    ld a, $77
    ldh [rNR22], a

    ; Channel 3: bass. Wave RAM can only be written while the channel's DAC
    ; is off, so load the sample before switching it on.
    xor a, a
    ldh [rNR30], a
    ld hl, WaveSample
    ld de, _AUD3WAVERAM
    ld b, 16
.wave
    ld a, [hl+]
    ld [de], a
    inc de
    dec b
    jr nz, .wave
    ld a, $80
    ldh [rNR30], a
    xor a, a
    ldh [rNR31], a
    ld a, %00100000 ; full volume
    ldh [rNR32], a

    ; Channel 4: percussion.
    ld a, $F1 ; loud, fading fast
    ldh [rNR42], a
    ret

; Advance the song by one step and start whatever it names.
NextNote:
    ld a, NOTE_FRAMES
    ld [wNoteTimer], a

    ; Fetch this step, wrapping at the end of the song.
    ld a, [wSongPos]
    ld c, a
    ld b, 0
    ld hl, Song
    add hl, bc
    ld a, [hl]
    ld d, a ; d = note index, or REST

    ld a, c
    inc a
    cp a, SongEnd - Song
    jr c, .stored
    xor a, a
.stored
    ld [wSongPos], a

    ld a, d
    cp a, REST
    jr z, .rest

    call PlayNote
    call DrawBar

    ; A noise hit on every fourth step.
    ld a, [wSongPos]
    and a, 3
    jr nz, .noPercussion
    ld a, $30 ; a short, high-pitched click
    ldh [rNR43], a
    ld a, AUDHIGH_RESTART
    ldh [rNR44], a
.noPercussion
    ret

.rest
    ; Silence the melody but leave the bass running.
    xor a, a
    ldh [rNR12], a
    ldh [rNR22], a
    ret

; Start note d on channels 1, 2 and 3.
PlayNote:
    ; Restore the envelopes, which a rest may have cleared.
    ld a, $B7
    ldh [rNR12], a
    ld a, $77
    ldh [rNR22], a

    ; de = NoteTable[d]
    ld a, d
    ld [wNote], a
    add a, a ; two bytes per entry
    ld c, a
    ld b, 0
    ld hl, NoteTable
    add hl, bc
    ld a, [hl+]
    ld e, a
    ld a, [hl]
    ld d, a

    ld a, e
    ldh [rNR13], a
    ld a, d
    or a, AUDHIGH_RESTART
    ldh [rNR14], a

    ; Harmony a major third up, dropping an octave if that runs off the table.
    ld a, [wNote]
    add a, 4
    cp a, NOTE_COUNT
    jr c, .harmony
    sub a, 12
.harmony
    add a, a
    ld c, a
    ld b, 0
    ld hl, NoteTable
    add hl, bc
    ld a, [hl+]
    ldh [rNR23], a
    ld a, [hl]
    or a, AUDHIGH_RESTART
    ldh [rNR24], a

    ; Bass alternates between the two notes of BassTable.
    ld a, [wSongPos]
    and a, %00000100
    rrca
    rrca ; 0 or 1
    add a, a
    ld c, a
    ld b, 0
    ld hl, BassTable
    add hl, bc
    ld a, [hl+]
    ldh [rNR33], a
    ld a, [hl]
    or a, AUDHIGH_RESTART
    ldh [rNR34], a
    ret

; -----------------------------------------------------------------------------
; Display
; -----------------------------------------------------------------------------

; Fill the bar to the pitch of the current note and pick a palette from it.
DrawBar:
    ld a, [wNote]
    inc a
    ld b, a
    ld hl, _SCRN0 + SCRN_VX_B * BAR_ROW
    ld c, BAR_WIDTH
.tile
    ld a, b
    or a, a
    jr z, .empty
    dec b
    ld a, TILE_BAR_ON
    jr .put
.empty
    ld a, TILE_BAR_OFF
.put
    ld [hl+], a
    dec c
    jr nz, .tile

    ld a, [wNote]
    and a, 3
    ld c, a
    ld b, 0
    ld hl, Palettes
    add hl, bc
    ld a, [hl]
    ldh [rBGP], a
    ret

; -----------------------------------------------------------------------------
; Data
; -----------------------------------------------------------------------------

SECTION "Song", ROM0[$1000]

; One chromatic octave. The assembler turns each frequency into a period.
NoteTable:
    NotePeriod 262 ; C4
    NotePeriod 277 ; C#4
    NotePeriod 294 ; D4
    NotePeriod 311 ; D#4
    NotePeriod 330 ; E4
    NotePeriod 349 ; F4
    NotePeriod 370 ; F#4
    NotePeriod 392 ; G4
    NotePeriod 415 ; G#4
    NotePeriod 440 ; A4
    NotePeriod 466 ; A#4
    NotePeriod 494 ; B4
    NotePeriod 523 ; C5
NoteTableEnd:

ASSERT NoteTableEnd - NoteTable == NOTE_COUNT * 2, "the note table is the wrong size"

; Two octaves below the melody, for the wave channel.
BassTable:
    NotePeriod 131 ; C3
    NotePeriod 196 ; G3
BassTableEnd:

; Note indices into NoteTable; REST holds the pitch channels quiet.
Song:
    db 0, 4, 7, 4,  5, 4, 2, REST
    db 0, 4, 7, 12, 11, 9, 7, REST
    db 5, 4, 2, 0,  2, 4, 5, REST
    db 7, 4, 2, 0,  0, REST, 0, REST
SongEnd:

; dl writes four bytes, little endian. Nothing in the hardware wants a 32-bit
; value, but the song is long enough that its length in frames deserves one.
SongLengthInFrames:
    dl (SongEnd - Song) * NOTE_FRAMES

WaveSample:
    ; 32 four-bit samples packed two to a byte: one triangle period.
    INCBIN "wave.bin"
WaveSampleEnd:

ASSERT WaveSampleEnd - WaveSample == 16, "wave RAM holds exactly 16 bytes"

; Reported while assembling, so the computed values are visible without
; disassembling the ROM.
PRINTLN "05-sound: ", NOTE_COUNT, " notes, song is ", SongEnd - Song, " steps"
PRINTLN "  C4 period ", 2048 - (131072 / 262), ", C5 period ", 2048 - (131072 / 523)
PRINTLN "  song runs ", ((SongEnd - Song) * NOTE_FRAMES) / 60, " seconds per loop"

SECTION "Tiles", ROM0[$1200]

Tiles:
    ; 0: blank
    REPT 8
    db %00000000, %00000000
    ENDR
    ; 1: bar filled
    REPT 8
    db %11111111, %11111111
    ENDR
    ; 2: bar empty, a light outline
    db %11111111, %00000000
    REPT 6
    db %10000001, %00000000
    ENDR
    db %11111111, %00000000
TilesEnd:

ASSERT TilesEnd - Tiles == 3 * 16

Palettes:
    db %11100100
    db %11011000
    db %11100000
    db %10010011

SECTION "Vars", WRAM0

wSongPos:
    ds 1
wNoteTimer:
    ds 1
wNote:
    ds 1
