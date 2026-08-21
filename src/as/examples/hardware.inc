; Minimal hardware register definitions, in the style of gbdev's hardware.inc.
; Guarded so it can be included more than once.
IF !DEF(HARDWARE_INC)
DEF HARDWARE_INC EQU 1

DEF _VRAM        EQU $8000
DEF _SCRN0       EQU $9800
DEF _OAMRAM      EQU $FE00

DEF rP1          EQU $FF00 ; joypad
DEF rDIV         EQU $FF04
DEF rTIMA        EQU $FF05
DEF rIF          EQU $FF0F ; interrupt flags
DEF rNR52        EQU $FF26 ; sound on/off
DEF rLCDC        EQU $FF40 ; LCD control
DEF rSTAT        EQU $FF41
DEF rSCY         EQU $FF42
DEF rSCX         EQU $FF43
DEF rLY          EQU $FF44 ; current scanline
DEF rBGP         EQU $FF47 ; background palette
DEF rIE          EQU $FFFF ; interrupt enable

; rLCDC bits
DEF LCDCF_OFF    EQU %00000000
DEF LCDCF_BGON   EQU %00000001
DEF LCDCF_OBJON  EQU %00000010
DEF LCDCF_BG8000 EQU %00010000
DEF LCDCF_ON     EQU %10000000

DEF SCRN_X       EQU 160 ; screen width in pixels
DEF SCRN_Y       EQU 144 ; screen height in pixels

ENDC
