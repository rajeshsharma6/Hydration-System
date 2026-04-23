; ==============================================================================
; FILE    : display.inc
; PROJECT : Hydration Monitoring System
;AUTHOR  : Caroline Fortune 
;
; DESCRIPTION
; -----------
; Six-digit 7-segment display multiplexing module.
; Timer0 generates a ~1 ms interrupt.  Each interrupt activates exactly one
; digit in the sequence 0-1-2-3-4-5-0-1-..., cycling at ~167 Hz.  At this
; rate, persistence of vision makes all six digits appear simultaneously lit.
;
; HARDWARE CONNECTIONS
;   PORTA RA0-RA5 : common-anode digit select lines (LOW = digit ON)
;   PORTD RD0-RD7 : segment data lines A through DP
;
; SEGMENT BUFFERS
;   Seg0 (0x57) = leftmost  digit    Seg3 (0x54) = 4th digit
;   Seg1 (0x56) = 2nd digit          Seg4 (0x53) = 5th digit
;   Seg2 (0x55) = 3rd digit          Seg5 (0x52) = rightmost digit
; Written by LOAD_SEGMENTS (checkingzone.inc) and LOAD_SEGMENTS_ZONE (SettingMode.inc).
;
; TIMER0 CONFIGURATION MATH  (4 MHz oscillator)
;   FOSC/4 = 1 MHz instruction clock
;   1:8 prescaler -> 125 kHz Timer0 clock
;   TMR0H period register = 125 -> 125/125,000 = 1 ms overflow period

; GHOSTING ISSUE AND SOLUTION
;   Switching PORTA (which digit is selected) while PORTD still holds the
;   previous digit's segment pattern briefly lights the NEW digit with the
;   OLD pattern - visible "ghosting".  Setting LATA=0xFF first turns all
;   digits off; then the new segment pattern is written; then the correct
;   digit select line is pulled low.  This eliminates ghosting entirely.
; ==============================================================================

init_display
    ; Configure Timer0 clock and prescaler.
    ; b'01000011': bits 7-5=010 (FOSC/4), bit 4=0 (sync), bits 3-0=0011 (1:8)
    BANKSEL     T0CON1
    MOVLW       b'01000011'
    MOVWF       T0CON1

    ; Set Timer0 period to 125 counts at 125 kHz = 1 ms per overflow.
    BANKSEL     TMR0H
    MOVLW       d'125'
    MOVWF       TMR0H
    CLRF        TMR0L               ; Clear low byte

    ; Enable Timer0 in 8-bit mode with 1:1 postscaler.
    ; b'10000000': bit 7=1 (enable), bit 4=0 (8-bit mode)
    BANKSEL     T0CON0
    MOVLW       b'10000000'
    MOVWF       T0CON0

    ; Clear all display state registers.
    BANKSEL     DigitIndex
    CLRF        DigitIndex          ; Start multiplexing from Digit 0
    BANKSEL     Seg0
    CLRF        Seg0
    BANKSEL     Seg1
    CLRF        Seg1
    BANKSEL     Seg2
    CLRF        Seg2
    BANKSEL     Seg3
    CLRF        Seg3
    BANKSEL     Seg4
    CLRF        Seg4
    BANKSEL     Seg5
    CLRF        Seg5

    CALL        load_display_test   ; Show "HELLO" splash
    RETURN

; display_isr - refresh one digit of the 7-segment display
; Called from the ISR in main.asm on every Timer0 overflow (~1 ms).
; Uses RETURN (not RETFIE) because it is a subroutine called from the ISR.
display_isr
    ; Blank ALL digits first to prevent ghosting between transitions.
    BANKSEL     LATA
    MOVLW       0xFF
    MOVWF       LATA                ; All digit select lines HIGH = all digits off

    ; Decode DigitIndex and jump to the appropriate digit handler.
    BANKSEL     DigitIndex
    MOVF        DigitIndex, W
    XORLW       0x00
    BTFSC       STATUS, Z
    GOTO        Digit_0

    BANKSEL     DigitIndex
    MOVF        DigitIndex, W
    XORLW       0x01
    BTFSC       STATUS, Z
    GOTO        Digit_1

    BANKSEL     DigitIndex
    MOVF        DigitIndex, W
    XORLW       0x02
    BTFSC       STATUS, Z
    GOTO        Digit_2

    BANKSEL     DigitIndex
    MOVF        DigitIndex, W
    XORLW       0x03
    BTFSC       STATUS, Z
    GOTO        Digit_3

    BANKSEL     DigitIndex
    MOVF        DigitIndex, W
    XORLW       0x04
    BTFSC       STATUS, Z
    GOTO        Digit_4

    BANKSEL     DigitIndex
    MOVF        DigitIndex, W
    XORLW       0x05
    BTFSC       STATUS, Z
    GOTO        Digit_5
    GOTO        nextDigit           ; Index out of range: just advance

; Each Digit_N block: write segment pattern to PORTD, then enable the digit.
Digit_0
    BANKSEL     Seg0
    MOVF        Seg0, W
    CALL        segout              ; Write to LATD
    BANKSEL     LATA
    BCF         LATA, 0             ; RA0 LOW = Digit 0 enabled
    GOTO        nextDigit

Digit_1
    BANKSEL     Seg1
    MOVF        Seg1, W
    CALL        segout
    BANKSEL     LATA
    BCF         LATA, 1             ; RA1 LOW = Digit 1 enabled
    GOTO        nextDigit

Digit_2
    BANKSEL     Seg2
    MOVF        Seg2, W
    CALL        segout
    BANKSEL     LATA
    BCF         LATA, 2
    GOTO        nextDigit

Digit_3
    BANKSEL     Seg3
    MOVF        Seg3, W
    CALL        segout
    BANKSEL     LATA
    BCF         LATA, 3
    GOTO        nextDigit

Digit_4
    BANKSEL     Seg4
    MOVF        Seg4, W
    CALL        segout
    BANKSEL     LATA
    BCF         LATA, 4
    GOTO        nextDigit

Digit_5
    BANKSEL     Seg5
    MOVF        Seg5, W
    CALL        segout
    BANKSEL     LATA
    BCF         LATA, 5             ; RA5 LOW = Digit 5 enabled

nextDigit
    ; Increment DigitIndex; wrap back to 0 after digit 5.
    BANKSEL     DigitIndex
    INCF        DigitIndex, F
    MOVF        DigitIndex, W
    SUBLW       0x06                ; 6 - DigitIndex
    BTFSC       STATUS, Z           ; Z=1 when DigitIndex == 6
    CLRF        DigitIndex          ; Wrap to 0
    RETURN

; segout - write segment pattern in W to LATD
; Hardware note: uncomment XORLW 0xFF if common-cathode hardware requires inversion.
segout
    ;XORLW      0xFF                ; Invert for common-cathode (not needed here)
    BANKSEL     LATD
    MOVWF       LATD                ; Drive segment lines
    RETURN

; load_display_test - load "HELLO " splash screen into segment buffers
load_display_test
    MOVLW       b'01010100'         ; H pattern
    BANKSEL     Seg0
    MOVWF       Seg0
    MOVLW       b'10010010'         ; E pattern
    BANKSEL     Seg1
    MOVWF       Seg1
    MOVLW       b'11010011'         ; L pattern
    BANKSEL     Seg2
    MOVWF       Seg2
    MOVLW       b'11010011'         ; L pattern
    BANKSEL     Seg3
    MOVWF       Seg3
    MOVLW       b'00010001'         ; O pattern
    BANKSEL     Seg4
    MOVWF       Seg4
    MOVLW       b'11111111'         ; Blank (6th digit)
    BANKSEL     Seg5
    MOVWF       Seg5
    RETURN

; seglookup - convert a decimal digit (0-9) to a 7-segment bit pattern
; Input  : W = digit value (lower nibble used; upper nibble masked)
; Output : W = 8-bit segment pattern matching the physical wiring on PORTD
; Uses BRW (Branch Relative to W) for a single-instruction computed jump.
seglookup
    ANDLW       0x0F                ; Mask to 0-15; only 0-9 are valid
    BRW                             ; Jump W entries into the table below
    RETLW       b'00010001'         ; 0
    RETLW       b'01111101'         ; 1
    RETLW       b'00110010'         ; 2
    RETLW       b'00111000'         ; 3
    RETLW       b'01011100'         ; 4
    RETLW       b'10011000'         ; 5
    RETLW       b'10000000'         ; 6
    RETLW       b'00111101'         ; 7
    RETLW       b'00000000'         ; 8
    RETLW       b'00001000'         ; 9
