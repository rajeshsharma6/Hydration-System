; ==============================================================================
; FILE    : config.inc
; PROJECT : Hydration Monitoring System
; TARGET  : PIC16F18877
; AUTHOR  : Rajesh Sharma
;
; DESCRIPTION
; -----------
; Hardware initialisation module.  The single routine init_ports configures:
;   - All five GPIO ports (TRIS direction, ANSEL mode, LAT initial state)
;   - PPS (Peripheral Pin Select) routing for the I2C SSP2 peripheral
;   - External interrupt polarity (falling edge from RTC SQW pin)
;   - Timer0 and global interrupt enable bits
;
; PIN ASSIGNMENT SUMMARY
; ----------------------
; PORTA  RA0-RA5  Outputs  - 7-segment common-anode digit select lines (mux)
; PORTB  RB1      I/O      - I2C SCL  (SSP2 clock)
;        RB2      I/O      - I2C SDA  (SSP2 data)
;        RB5      Output   - Green status LED (active HIGH)
; PORTC  RC2      Output   - Buzzer PWM (CCP1 routed via PPS in buzzer.inc)
;        RC3      Input    - DIP switch pin 1 (LSB)
;        RC4      Input    - DIP switch pin 2
;        RC5      Input    - DIP switch pin 3 (toggle)
;        RC6      Output   - UART TX (to Bluetooth module RXD)
;        RC7      Input    - UART RX (from Bluetooth module TXD)
; PORTD  RD0-RD7  Outputs  - 7-segment segment lines A-G plus DP
; PORTE  RE0      Input    - Hydration button (active HIGH)
;        RE1      Input    - Zone 4 alarm silence / Setting Mode decrement (active LOW)
;
; KEY REGISTER CONCEPTS
; ---------------------
; TRISx : I/O  1 = input   0 = output (.
; ANSELx: Mode       1 = analog 
;                    0 = digital 
; LATx  : Output latch. Write to drive the pin; read to see what was last written.
; ==============================================================================

; ------------------------------------------------------------------------------
; init_ports
; Configures all I/O ports, PPS, and interrupt control registers.
; Must be called once as the very first action in begin (main.asm).
; ------------------------------------------------------------------------------
init_ports
    ; ---- PORTA : digit select lines for 7-segment display --------
    BANKSEL     TRISA
    CLRF        TRISA               ; All PORTA pins = outputs
    BANKSEL     ANSELA
    CLRF        ANSELA              ; All PORTA pins = digital (not ADC)
    BANKSEL     LATA
    CLRF        LATA                ; All digit selects LOW = all digits off

    ; ---- PORTB : I2C bus + status LED ----------------------------
    ; RB5 is the only output (LED).  RB1 and RB2 are I2C bidirectional 
    BANKSEL     TRISB
    MOVLW       B'11011111'
    MOVWF       TRISB
    ; Pre-load latch: RB1=1, RB2=1 (I2C bus idle HIGH), RB5=0 (LED off).
    BANKSEL     LATB
    MOVLW       B'00000110'
    MOVWF       LATB
    BANKSEL     ANSELB
    CLRF        ANSELB              ; All PORTB pins = digital

    ; ---- PORTC : buzzer output + UART + DIP switches -------------
    ; RC7=in (UART RX), RC5/4/3=in (DIP switches), RC6=out (TX), RC2=out (PWM)
    ; TRISC = 1011 1000 : bits 7,5,4,3 = inputs; bits 6,2,1,0 = outputs
    BANKSEL     TRISC
    MOVLW       b'10111000'
    MOVWF       TRISC
    BANKSEL     ANSELC
    CLRF        ANSELC              ; All PORTC pins = digital

    ; ---- PORTD : 7-segment segment lines A-G and DP -------------
    ; All eight pins are outputs driving the segment cathodes.
    ; LATD=0x00 ensures all segments are off.
    BANKSEL     TRISD
    CLRF        TRISD               ; All PORTD pins = outputs
    BANKSEL     ANSELD
    CLRF        ANSELD              ; All PORTD pins = digital
    BANKSEL     LATD
    CLRF        LATD                ; All segments off

    ; ---- PORTE : user buttons ------------------------------------
    ; RE0 = hydration button (active HIGH), RE1 = silence/settings (active LOW).
    ; TRISE = 0000 0111 : RE0,RE1,RE2 = inputs
    BANKSEL     TRISE
    MOVLW       B'00000111'
    MOVWF       TRISE
    BANKSEL     ANSELE
    CLRF        ANSELE              ; All PORTE pins = digital

    ; ---- PPS UNLOCK SEQUENCE ------------------------------------
    BANKSEL     PPSLOCK
    MOVLW       0x55
    MOVWF       PPSLOCK             ; Key byte 1
    MOVLW       0xAA
    MOVWF       PPSLOCK             ; Key byte 2
    BCF         PPSLOCK, 0          ; Clear PPSLOCKED bit = PPS unlocked

    ; ---- PPS INPUT routing : RB1 -> SSP2 SCL, RB2 -> SSP2 SDA 
    ; SSP2CLKPPS / SSP2DATPPS
    ; 0x09 = RB1 (Port B bit 1), 0x0A = RB2 (Port B bit 2)
    BANKSEL     SSP2CLKPPS
    MOVLW       0x09                ; RB1 is the SCL input for SSP2
    MOVWF       SSP2CLKPPS
    MOVLW       0x0A                ; RB2 is the SDA input for SSP2
    MOVWF       SSP2DATPPS

    ; ---- PPS OUTPUT routing : SSP2 SCL -> RB1, SDA -> RB2 
    ; RB1PPS / RB2PPS 
    ; 0x16 = SSP2 SCL output, 0x17 = SSP2 SDA output.
    BANKSEL     RB1PPS
    MOVLW       0x16                ; Route SSP2 SCL output to RB1
    MOVWF       RB1PPS
    MOVLW       0x17                ; Route SSP2 SDA output to RB2
    MOVWF       RB2PPS

    ; ---- PPS RE-LOCK -------------------------------------------
    BANKSEL     PPSLOCK
    MOVLW       0x55
    MOVWF       PPSLOCK             ; Key byte 1
    MOVLW       0xAA
    MOVWF       PPSLOCK             ; Key byte 2
    BSF         PPSLOCK, 0          ; Set PPSLOCKED bit = PPS locked

    ; ---- External interrupt configuration -----------------------
    ; The DS1307 SQW pin is connected to the external INT input.
    BANKSEL     PIR0
    BCF         PIR0, INTF          ; Clear any stale INTF flag before enabling

    BANKSEL     INTCON
    BCF         INTCON, INTEDG      ; INTEDG=0 = falling-edge trigger

    ; Start with external INT disabled; 
    BANKSEL     PIE0
    BCF         PIE0, INTE          ; External INT disabled for now

    ; ---- Global and peripheral interrupt enable -----------------
    ; Two-level interrupt enable on PIC16:
    ;   GIE  (bit 7 INTCON) : master gate - blocks ALL interrupts if 0
    ;   PEIE (bit 6 INTCON) : peripheral gate - blocks peripheral interrupts if 0
    ; Both must be 1 for Timer0 or INTF to fire.
    BANKSEL     INTCON
    BSF         INTCON, PEIE        ; Enable peripheral interrupts
    BSF         INTCON, GIE         ; Enable global interrupts

    ; ---- Timer0 interrupt enable --------------------------------
    ; TMR0IE is bit 5 of PIE0.  Timer0 overflow fires display_isr
    ; every ~1 ms to multiplex the 7-segment display.
    BANKSEL     PIE0
    BSF         PIE0, 5             ; Enable Timer0 overflow interrupt

    BANKSEL     INTCON
    BSF         INTCON, 6           ; PEIE again
    BSF         INTCON, 7           ; GIE  again

    RETURN
