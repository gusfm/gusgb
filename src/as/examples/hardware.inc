; Hardware register definitions, in the style of gbdev's hardware.inc.
; Only the names the examples in this directory use are defined; the values
; and spellings follow the canonical file so the examples read like ordinary
; RGBDS source.
;
; Guarded so it can be included more than once.
IF !DEF(HARDWARE_INC)
DEF HARDWARE_INC EQU 1

; -----------------------------------------------------------------------------
; Memory map
; -----------------------------------------------------------------------------
DEF _VRAM         EQU $8000 ; $8000-$9FFF
DEF _VRAM8000     EQU $8000 ; tile block 0, unsigned tile ids
DEF _VRAM8800     EQU $8800 ; tile block 1, signed tile ids
DEF _VRAM9000     EQU $9000 ; tile block 2
DEF _SCRN0        EQU $9800 ; tile map 0, 32x32 bytes
DEF _SCRN1        EQU $9C00 ; tile map 1, 32x32 bytes
DEF _SRAM         EQU $A000 ; cartridge RAM
DEF _RAM          EQU $C000 ; work RAM
DEF _OAMRAM       EQU $FE00 ; 40 sprites, 4 bytes each
DEF _AUD3WAVERAM  EQU $FF30 ; 16 bytes of 4-bit samples
DEF _HRAM         EQU $FF80 ; $FF80-$FFFE

DEF SCRN_X        EQU 160 ; screen width in pixels
DEF SCRN_Y        EQU 144 ; screen height in pixels
DEF SCRN_X_B      EQU 20  ; screen width in tiles
DEF SCRN_Y_B      EQU 18  ; screen height in tiles
DEF SCRN_VX_B     EQU 32  ; tile map width in tiles
DEF SCRN_VY_B     EQU 32  ; tile map height in tiles

; -----------------------------------------------------------------------------
; Joypad -- $FF00
; -----------------------------------------------------------------------------
DEF rP1           EQU $FF00

DEF P1F_GET_DPAD  EQU %00100000 ; select the direction row
DEF P1F_GET_BTN   EQU %00010000 ; select the action row
DEF P1F_GET_NONE  EQU %00110000 ; select neither

; Bits within a selected row. They read as 0 when pressed.
DEF PADF_DOWN     EQU %10000000
DEF PADF_UP       EQU %01000000
DEF PADF_LEFT     EQU %00100000
DEF PADF_RIGHT    EQU %00010000
DEF PADF_START    EQU %00001000
DEF PADF_SELECT   EQU %00000100
DEF PADF_B        EQU %00000010
DEF PADF_A        EQU %00000001

; -----------------------------------------------------------------------------
; Serial -- $FF01-$FF02 (stubbed by the emulator, listed for completeness)
; -----------------------------------------------------------------------------
DEF rSB           EQU $FF01
DEF rSC           EQU $FF02

; -----------------------------------------------------------------------------
; Timer -- $FF04-$FF07
; -----------------------------------------------------------------------------
DEF rDIV          EQU $FF04
DEF rTIMA         EQU $FF05
DEF rTMA          EQU $FF06
DEF rTAC          EQU $FF07

DEF TACF_STOP     EQU %00000000
DEF TACF_START    EQU %00000100
DEF TACF_4KHZ     EQU %00000000 ;   4096 Hz
DEF TACF_262KHZ   EQU %00000001 ; 262144 Hz
DEF TACF_65KHZ    EQU %00000010 ;  65536 Hz
DEF TACF_16KHZ    EQU %00000011 ;  16384 Hz

; -----------------------------------------------------------------------------
; Interrupts -- $FF0F and $FFFF
; -----------------------------------------------------------------------------
DEF rIF           EQU $FF0F
DEF rIE           EQU $FFFF

DEF IEF_VBLANK    EQU %00000001
DEF IEF_STAT      EQU %00000010
DEF IEF_TIMER     EQU %00000100
DEF IEF_SERIAL    EQU %00001000
DEF IEF_JOYPAD    EQU %00010000

; -----------------------------------------------------------------------------
; Audio -- $FF10-$FF26
; -----------------------------------------------------------------------------
DEF rNR10         EQU $FF10 ; ch1 sweep
DEF rNR11         EQU $FF11 ; ch1 duty and length
DEF rNR12         EQU $FF12 ; ch1 volume envelope
DEF rNR13         EQU $FF13 ; ch1 period low
DEF rNR14         EQU $FF14 ; ch1 period high and control
DEF rNR21         EQU $FF16 ; ch2 duty and length
DEF rNR22         EQU $FF17 ; ch2 volume envelope
DEF rNR23         EQU $FF18 ; ch2 period low
DEF rNR24         EQU $FF19 ; ch2 period high and control
DEF rNR30         EQU $FF1A ; ch3 DAC enable
DEF rNR31         EQU $FF1B ; ch3 length
DEF rNR32         EQU $FF1C ; ch3 output level
DEF rNR33         EQU $FF1D ; ch3 period low
DEF rNR34         EQU $FF1E ; ch3 period high and control
DEF rNR41         EQU $FF20 ; ch4 length
DEF rNR42         EQU $FF21 ; ch4 volume envelope
DEF rNR43         EQU $FF22 ; ch4 frequency and randomness
DEF rNR44         EQU $FF23 ; ch4 control
DEF rNR50         EQU $FF24 ; master volume
DEF rNR51         EQU $FF25 ; panning
DEF rNR52         EQU $FF26 ; audio on/off

DEF AUDLEN_DUTY_12_5 EQU %00000000
DEF AUDLEN_DUTY_25   EQU %01000000
DEF AUDLEN_DUTY_50   EQU %10000000
DEF AUDLEN_DUTY_75   EQU %11000000

DEF AUDENV_UP     EQU %00001000
DEF AUDENV_DOWN   EQU %00000000

DEF AUDHIGH_RESTART      EQU %10000000
DEF AUDHIGH_LENGTH_ON    EQU %01000000
DEF AUDHIGH_LENGTH_OFF   EQU %00000000

; -----------------------------------------------------------------------------
; LCD -- $FF40-$FF4B
; -----------------------------------------------------------------------------
DEF rLCDC         EQU $FF40 ; LCD control
DEF rSTAT         EQU $FF41 ; LCD status
DEF rSCY          EQU $FF42 ; background scroll Y
DEF rSCX          EQU $FF43 ; background scroll X
DEF rLY           EQU $FF44 ; current scanline
DEF rLYC          EQU $FF45 ; scanline compare
DEF rDMA          EQU $FF46 ; OAM DMA source, high byte
DEF rBGP          EQU $FF47 ; background palette
DEF rOBP0         EQU $FF48 ; sprite palette 0
DEF rOBP1         EQU $FF49 ; sprite palette 1
DEF rWY           EQU $FF4A ; window Y
DEF rWX           EQU $FF4B ; window X plus 7

DEF LCDCF_OFF     EQU %00000000 ; LCD off
DEF LCDCF_ON      EQU %10000000 ; LCD on
DEF LCDCF_WIN9800 EQU %00000000 ; window tile map at $9800
DEF LCDCF_WIN9C00 EQU %01000000 ; window tile map at $9C00
DEF LCDCF_WINOFF  EQU %00000000 ; window off
DEF LCDCF_WINON   EQU %00100000 ; window on
DEF LCDCF_BG8800  EQU %00000000 ; tile data at $8800, signed ids
DEF LCDCF_BG8000  EQU %00010000 ; tile data at $8000, unsigned ids
DEF LCDCF_BG9800  EQU %00000000 ; background tile map at $9800
DEF LCDCF_BG9C00  EQU %00001000 ; background tile map at $9C00
DEF LCDCF_OBJ8    EQU %00000000 ; 8x8 sprites
DEF LCDCF_OBJ16   EQU %00000100 ; 8x16 sprites
DEF LCDCF_OBJOFF  EQU %00000000 ; sprites off
DEF LCDCF_OBJON   EQU %00000010 ; sprites on
DEF LCDCF_BGOFF   EQU %00000000 ; background off
DEF LCDCF_BGON    EQU %00000001 ; background on

DEF STATF_LYC     EQU %01000000 ; interrupt on LY == LYC
DEF STATF_MODE10  EQU %00100000 ; interrupt on OAM scan
DEF STATF_MODE01  EQU %00010000 ; interrupt on VBlank
DEF STATF_MODE00  EQU %00001000 ; interrupt on HBlank
DEF STATF_LYCF    EQU %00000100 ; LY == LYC right now
DEF STATF_HBL     EQU %00000000 ; mode 0
DEF STATF_VBL     EQU %00000001 ; mode 1
DEF STATF_OAM     EQU %00000010 ; mode 2
DEF STATF_LCD     EQU %00000011 ; mode 3
DEF STATF_BUSY    EQU %00000010 ; VRAM or OAM is being read

; -----------------------------------------------------------------------------
; Sprite attributes, as laid out in OAM
; -----------------------------------------------------------------------------
DEF OAMA_Y        EQU 0 ; screen Y plus 16
DEF OAMA_X        EQU 1 ; screen X plus 8
DEF OAMA_TILEID   EQU 2
DEF OAMA_FLAGS    EQU 3
DEF sizeof_OAM_ATTRS EQU 4
DEF OAM_COUNT     EQU 40

DEF OAMF_PRI      EQU %10000000 ; behind background colors 1-3
DEF OAMF_YFLIP    EQU %01000000
DEF OAMF_XFLIP    EQU %00100000
DEF OAMF_PAL0     EQU %00000000 ; DMG: use OBP0
DEF OAMF_PAL1     EQU %00010000 ; DMG: use OBP1
DEF OAMF_BANK0    EQU %00000000 ; CGB: tile from VRAM bank 0
DEF OAMF_BANK1    EQU %00001000 ; CGB: tile from VRAM bank 1
DEF OAMF_PALMASK  EQU %00000111 ; CGB: palette number

; -----------------------------------------------------------------------------
; Game Boy Color -- $FF4D-$FF70
; -----------------------------------------------------------------------------
DEF rKEY1         EQU $FF4D ; speed switch
DEF rVBK          EQU $FF4F ; VRAM bank
DEF rHDMA1        EQU $FF51 ; DMA source, high
DEF rHDMA2        EQU $FF52 ; DMA source, low
DEF rHDMA3        EQU $FF53 ; DMA destination, high
DEF rHDMA4        EQU $FF54 ; DMA destination, low
DEF rHDMA5        EQU $FF55 ; DMA length and mode
DEF rBCPS         EQU $FF68 ; background palette index
DEF rBCPD         EQU $FF69 ; background palette data
DEF rOCPS         EQU $FF6A ; sprite palette index
DEF rOCPD         EQU $FF6B ; sprite palette data
DEF rSVBK         EQU $FF70 ; work RAM bank

DEF KEY1F_DBLSPEED EQU %10000000 ; read: running at double speed
DEF KEY1F_PREPARE  EQU %00000001 ; write: switch on the next STOP

DEF BCPSF_AUTOINC EQU %10000000 ; advance the index after each write
DEF OCPSF_AUTOINC EQU %10000000

DEF HDMA5F_MODE_GP  EQU %00000000 ; general purpose, all at once
DEF HDMA5F_MODE_HBL EQU %10000000 ; one block per HBlank

; Background tile attributes, stored in VRAM bank 1.
DEF BGATTRF_PRI      EQU %10000000 ; in front of sprites
DEF BGATTRF_YFLIP    EQU %01000000
DEF BGATTRF_XFLIP    EQU %00100000
DEF BGATTRF_BANK0    EQU %00000000 ; tile from VRAM bank 0
DEF BGATTRF_BANK1    EQU %00001000 ; tile from VRAM bank 1
DEF BGATTRF_PALMASK  EQU %00000111

ENDC
