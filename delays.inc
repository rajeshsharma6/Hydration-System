; ==============================================================================
; FILE    : delays.inc
; PROJECT : Hydration Monitoring System
; TARGET  : PIC16F18877
; AUTHOR  : Rajesh Sharma
;
; DESCRIPTION
; -----------
; Software blocking delay routines calibrated for a 4 MHz oscillator.
; All delays are produced by counting CPU instruction cycles in nested loops.

;
; TIMING DERIVATION
; -----------------
; Inner loop (Delay_500micro):
;   DECFSZ takes 1 cycle (3 on the final skip); GOTO takes 2 cycles.
;   Per iteration = 3 cycles = 3 us.  163 iterations -> 489 us + overhead ~= 500 us.
;
; Middle loop (Delay_10milli):
;   20 calls to Delay_500micro = 20 * ~502 us = ~10.1 ms.
;
; Outer loop (Delay_1000milli):
;   100 calls to Delay_10milli = 100 * ~10.1 ms = ~1010 ms.
;
; NOTE:  BLOCKING delays. Timer0/Timer1 interrupts still fire during the delay, so the
; 7-segment display continues to be multiplexed correctly.
; ==============================================================================

; ------------------------------------------------------------------------------
; Delay_1000milli - approximately 1000 ms (1 second) blocking delay
; Outer loop: 100 iterations, each calling Delay_10milli
; ------------------------------------------------------------------------------
Delay_1000milli
    MOVLW       d'100'              ; Load outer loop count into W
    MOVWF       DELAY_S             ; Store in outer counter register

d_outerloop
    CALL        Delay_10milli       ; ~10.1 ms per iteration
    DECFSZ      DELAY_S, 1          ; Decrement; skip next if zero
    GOTO        d_outerloop         ; Not zero yet: loop again
    RETURN                          ; Counter reached zero: done

; ------------------------------------------------------------------------------
; Delay_10milli - approximately 10 ms blocking delay
; Middle loop: 20 iterations, each calling Delay_500micro
; ------------------------------------------------------------------------------
Delay_10milli
    MOVLW       d'20'               ; Load middle loop count
    MOVWF       DELAY_MS            ; Store in middle counter register

d_middleloop
    CALL        Delay_500micro      ; ~502 us per iteration
    DECFSZ      DELAY_MS, 1         ; Decrement; skip next if zero
    GOTO        d_middleloop        ; Not zero yet: loop again
    RETURN

; ------------------------------------------------------------------------------
; Delay_500micro - approximately 500 us blocking delay
; Inner loop: 163 iterations of a 3-cycle decrement-and-branch loop
; ------------------------------------------------------------------------------
Delay_500micro
    MOVLW       d'163'              ; Load inner loop count
    MOVWF       DELAY_US            ; Store in inner counter register

d_innerloop
    DECFSZ      DELAY_US, 1         ; Decrement; 1 cycle (3 on final skip)
    GOTO        d_innerloop         ; 2 cycles while not zero
    RETURN
