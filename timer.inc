; ==============================================================================
; FILE    : timer.inc
; PROJECT : Hydration Monitoring System
; AUTHOR  : Rajesh Sharma
;
; DESCRIPTION
; -----------
; Timer1 configuration and 1-second software tick .
; Timer1 is a 16-bit hardware counter used to produce accurate time references
; for the buzzer interval counting and display blink control.
;
; Three toggle flags are maintained and used across the project:
;   TIMER_TOGGLE_HALFSEC  - bit 0 flips every 500 ms (every Timer1 overflow).
;                           Used by Zone 3 LED for 0.5 s blink rate.
;   TIMER_TOGGLE_BUZZER   - bit 0 flips every 1 second (every 2 overflows).
;                           Used by Zone 2 LED and buzzer interval edge detection.
;   TIMER_TOGGLE_DISPL    - bit 0 flips every 1 second.
;                           Used by LOAD_SEGMENTS to blink dashes in Zone 4.
;
; TIMER1 CONFIGURATION MATH  (4 MHz oscillator)
; -----------------------------------------------
; Instruction clock  = FOSC/4 = 1 MHz
; Timer1 clock       = instruction clock / prescaler = 1 MHz / 8 = 125 kHz
; Each timer tick    = 1 / 125,000 = 8 us
; Maximum overflow   = 65,536 ticks * 8 us = 524,288 us (~524 ms)
;
; We need exactly 500 ms per overflow, so we preload the timer:
;   Target ticks     = 500,000 us / 8 us = 62,500 ticks
;   Preload value    = 65,536 - 62,500 = 3,036 = 0x0BDC
;     TMR1H = 0x0B = b'00001011'
;     TMR1L = 0xDC = b'11011100'
;
; T1CLK register : bits 3-0 = 0001 selects FOSC/4 clock source
; T1CON register : bits 5-4 = 11 selects 1:8 prescaler; bit 0 = 1 enables timer
; PIR4  register : bit 0 = TMR1IF overflow flag (set by hardware, cleared by firmware)
; ==============================================================================

; ------------------------------------------------------------------------------
; init_timer1
; Configures Timer1 and initialises all software timing flag registers.
; ------------------------------------------------------------------------------
init_timer1
    ; Set Timer1 clock source to FOSC/4.
    BANKSEL     T1CLK
    MOVLW       b'00000001'         ; Bits 3-0 = 0001 = FOSC/4
    MOVWF       T1CLK

    ; Preload Timer1 for the first 500 ms period.
    MOVLW       b'00001011'         ; TMR1H = 0x0B (high byte of 3,036)
    MOVWF       TMR1H
    MOVLW       b'11011100'         ; TMR1L = 0xDC (low byte of 3,036)
    MOVWF       TMR1L

    ; Clear the Timer1 overflow flag before enabling the timer.
    ; A stale set flag would cause an immediate false overflow on startup.
    BANKSEL     PIR4
    BCF         PIR4, 0             ; Clear TMR1IF

    ; Configure Timer1: 1:8 prescaler, timer ON.
    ; Bits 5-4 = 11 = 1:8 prescaler.  Bit 0 = 1 = timer enabled.
    BANKSEL     T1CON
    MOVLW       b'00110001'
    MOVWF       T1CON

    ; Initialise all software timing flags to 0.
    BANKSEL     TIMER_TOGGLE_BUZZER
    CLRF        TIMER_TOGGLE_BUZZER     ; 1-second buzzer heartbeat starts low
    CLRF        TIMER_TOGGLE_DISPL      ; 1-second display blink starts low
    CLRF        TIMER_OVERFLOW_COUNTER  ; No overflows yet
    BANKSEL     TIMER_TOGGLE_HALFSEC
    CLRF        TIMER_TOGGLE_HALFSEC    ; 500 ms LED blink starts low
    RETURN

; ------------------------------------------------------------------------------
; timer1_run
; Called every pass of MAIN_LOOP.  Checks whether Timer1 has overflowed.
; If not, returns immediately 
; If it has overflowed:
;   1. Reloads the preload value for the next 500 ms period.
;   2. Toggles TIMER_TOGGLE_HALFSEC (every overflow = every 500 ms).
;   3. After every second overflow (= 1 second elapsed):
;       - Resets TIMER_OVERFLOW_COUNTER.
;       - Toggles TIMER_TOGGLE_BUZZER and TIMER_TOGGLE_DISPL.
; ------------------------------------------------------------------------------
timer1_run
    ; Exit immediately if Timer1 has not overflowed yet.
    BANKSEL     PIR4
    BTFSS       PIR4, 0             ; TMR1IF set? Skip if yes.
    RETURN                          ; Not set: nothing to do this pass

    ; Timer1 overflowed: clear the flag so it can be set again.
    BCF         PIR4, 0             ; Clear TMR1IF

    ; Stop Timer1, reload the preload value, then restart.
    BANKSEL     T1CON
    BCF         T1CON, 0            ; Timer1 OFF during reload
    BANKSEL     TMR1H
    MOVLW       b'00001011'
    MOVWF       TMR1H               ; Reload high byte (0x0B)
    MOVLW       b'11011100'
    MOVWF       TMR1L               ; Reload low byte  (0xDC)
    BANKSEL     T1CON
    BSF         T1CON, 0            ; Timer1 ON again

    ; Toggle the 500 ms flag on every overflow.
    ; Zone 3 for its faster LED blink rate.
    BANKSEL     TIMER_TOGGLE_HALFSEC
    MOVLW       b'00000001'
    XORWF       TIMER_TOGGLE_HALFSEC, F ; Flip bit 0 every 500 ms

    ; Count overflows toward 1 second.
    BANKSEL     TIMER_OVERFLOW_COUNTER
    INCF        TIMER_OVERFLOW_COUNTER, F

    ; Has the counter reached 2?  (2 overflows * 500 ms = 1 second)
    MOVLW       d'2'
    SUBWF       TIMER_OVERFLOW_COUNTER, W   ; W = OVERFLOW_COUNTER - 2
    BTFSS       STATUS, Z                   ; Z=1 means exactly 2
    RETURN                                  ; Not yet: exit

    ; Exactly 2 overflows = 1 second has elapsed.
    CLRF        TIMER_OVERFLOW_COUNTER      ; Reset for next second

    ; Toggle the 1-second buzzer heartbeat flag.
    BANKSEL     TIMER_TOGGLE_BUZZER
    MOVLW       b'00000001'
    XORWF       TIMER_TOGGLE_BUZZER, F

    ; Toggle the 1-second display blink flag.
    ; LOAD_SEGMENTS reads this to alternate dashes on/off in Zone 4.
    BANKSEL     TIMER_TOGGLE_DISPL
    MOVLW       b'00000001'
    XORWF       TIMER_TOGGLE_DISPL, F
    RETURN
