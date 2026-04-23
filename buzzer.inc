; ==============================================================================
; FILE    : buzzer.inc
; PROJECT : Hydration Monitoring System
; TARGET  : PIC16F18877
; AUTHOR  : Rajesh Sharma
;
; DESCRIPTION
; -----------
; Buzzer PWM driver and zone-based alarm escalation module.
; An 8-ohm speaker is driven via a 2N4401 NPN transistor connected to pin RC2.
; CCP1  generates the PWM tone; 
;Timer2 is the timebase that determines the PWM frequency.

; ZONE ALARM BEHAVIOUR
; --------------------
; Zone 1  : Buzzer OFF.  LED (RB5) OFF.
; Zone 2  : 500 Hz tone for 1 second, every 15 minutes.
;           LED blinks with 1-second period (using TIMER_TOGGLE_BUZZER).
; Zone 3  : 1000 Hz tone for 1 second, every 5 minutes.
;           LED blinks with 0.5-second period (using TIMER_TOGGLE_HALFSEC).
; Zone 4  : 2000 Hz continuous.  LED steady ON.  RE1 can silence.
;
; PWM FREQUENCY CALCULATION  (4 MHz oscillator, FOSC/4 = 1 MHz instruction clock)
; ---------------------------------------------------------------------------------
; PWM frequency = FOSC / (4 * prescaler * (T2PR + 1))
;
;   Zone 2 (500 Hz) : prescaler=8 -> 4e6/(4*8*250) = 500 Hz    T2PR=249
;   Zone 3 (1kHz)   : prescaler=4 -> 4e6/(4*4*250) = 1000 Hz   T2PR=249
;   Zone 4 (2kHz)   : prescaler=4 -> 4e6/(4*4*125) = 2000 Hz   T2PR=124
;
; T2CON register
;   Bit 7    : Timer2 ON (1) / OFF (0)
;   Bits 6-4 : Prescaler select.  010 = 1:4,  011 = 1:8
;
; CCP1CON register
;   Bit 7    : CCP1 module enable
;   Bits 3-0 : 1111 = PWM mode
;
; INTERMITTENT BEEP 
; ---------------------------
; Zones 2 and 3 use a two-level counter:
;   BUZZ_SEC_CNT   counts individual seconds (0-59).
;   ZONE2_MIN_CNT / ZONE3_MIN_CNT counts elapsed minutes.
; When the minute counter reaches its threshold (15 for Zone 2, 5 for Zone 3),
; BEEP_ACTIVE is set for exactly one second, then cleared.
; The 1-second edge is detected by comparing TIMER_TOGGLE_BUZZER against
; BUZZ_PREV_TOG (stored previous value).  When they differ, a new second tick
; has occurred.
; ==============================================================================

; ------------------------------------------------------------------------------
; init_buzzer_PWM
; Configures the CCP1 PWM  and initialises all interval counters.
; Must be called after init_ports  so that the PPS unlock
; here can route CCP1 to RC2.
; ------------------------------------------------------------------------------
init_buzzer_PWM

    BANKSEL     INTCON
    BCF         INTCON, GIE         ; Disable global interrup
    BANKSEL     PPSLOCK
    MOVLW       0x55
    MOVWF       PPSLOCK             ; Unlock key byte 1
    MOVLW       0xAA
    MOVWF       PPSLOCK             ; Unlock key byte 2
    BCF         PPSLOCK, 0          ; PPS unlocked

    ; Route CCP1 output to RC2 (the buzzer pin).
    ; 0x09 is the PPS source code for CCP1 on this device.
    BANKSEL     RC2PPS
    MOVLW       0x09
    MOVWF       RC2PPS

    ; Re-lock PPS immediately after the single routing change.
    BANKSEL     PPSLOCK
    MOVLW       0x55
    MOVWF       PPSLOCK
    MOVLW       0xAA
    MOVWF       PPSLOCK
    BSF         PPSLOCK, 0          ; PPS locked

    BANKSEL     INTCON
    BSF         INTCON, GIE         ; Re-enable global interrupts

    ; Set Timer2 clock source to FOSC/4 (1 MHz instruction clock).
    ; This is the reference frequency for the PWM period calculation.
    BANKSEL     T2CLKCON
    MOVLW       b'00000001'         ; Bits 3-0 = 0001 = FOSC/4
    MOVWF       T2CLKCON

    ; Configure CCP1 for PWM mode, initially disabled (bit 7 = 0).
    ; Bits 3-0 = 1111 selects PWM mode on this device.
    BANKSEL     CCP1CON
    MOVLW       b'00001111'         ; Disabled PWM mode; enabled in buzz_on
    MOVWF       CCP1CON

    ; Initialise PREV_ZONE so the first call to Zone_2/3/4 always
    ; triggers a full Timer2 reconfiguration (zone change from 1 is guaranteed).
    BANKSEL     PREV_ZONE
    MOVLW       d'1'
    MOVWF       PREV_ZONE

    ; Clear all interval timing counters so they start from a known state.
    BANKSEL     BUZZ_PREV_TOG
    CLRF        BUZZ_PREV_TOG       ; No previous toggle edge stored yet
    CLRF        BUZZ_SEC_CNT        ; Second counter starts at 0
    CLRF        ZONE2_MIN_CNT       ; Zone 2 minute counter starts at 0
    CLRF        ZONE3_MIN_CNT       ; Zone 3 minute counter starts at 0
    CLRF        BEEP_ACTIVE         ; No active beep on startup
    RETURN

; ------------------------------------------------------------------------------
; process_zones
; calls correct zone routine based on ZONE (1-4).
; Called every pass of MAIN_LOOP so the buzzer and LED are always up-to-date.
; Input  : ZONE register (set by DETERMINE_ZONE in checkingzone.inc)
; Output : Timer2/CCP1/LATB modified to reflect the current zone state
; ------------------------------------------------------------------------------
process_zones
    BANKSEL     ZONE
    MOVF        ZONE, W
    XORLW       d'1'                ; Does ZONE == 1?
    BTFSS       STATUS, Z           ; Z=1 means yes
    GOTO        check_zone2
    GOTO        Zone_1_Alarm_Control

check_zone2
    BANKSEL     ZONE
    MOVF        ZONE, W
    XORLW       d'2'                ; Does ZONE == 2?
    BTFSS       STATUS, Z
    GOTO        check_zone3
    GOTO        Zone_2_Alarm_Control

check_zone3
    BANKSEL     ZONE
    MOVF        ZONE, W
    XORLW       d'3'                ; Does ZONE == 3?
    BTFSS       STATUS, Z
    GOTO        Zone_4_Alarm_Control
    GOTO        Zone_3_Alarm_Control

; ==============================================================================
; Zone_1_Alarm_Control
; Device is within safe hydration window.  All alarms off.
; Resets all interval counters so Zone 2/3 beep timing restarts fresh on entry.
; ==============================================================================
Zone_1_Alarm_Control
    BANKSEL     PREV_ZONE
    MOVLW       d'1'
    MOVWF       PREV_ZONE           ; Record zone for change detection

    ; Reset all interval counters so Zone 2/3 begins a fresh cycle.
    BANKSEL     BUZZ_SEC_CNT
    CLRF        BUZZ_SEC_CNT
    CLRF        ZONE2_MIN_CNT
    CLRF        ZONE3_MIN_CNT
    CLRF        BEEP_ACTIVE

    CALL        buzz_off            ; Ensure buzzer is silent
    BANKSEL     LATB
    BCF         LATB, 5             ; RB5 LED off
    RETURN

; ==============================================================================
; Zone_2_Alarm_Control
; 500 Hz tone for 1 second every 15 minutes.
; LED blinks with 1-second period.
; ==============================================================================
Zone_2_Alarm_Control

    BANKSEL     PREV_ZONE
    MOVF        PREV_ZONE, W
    XORLW       d'2'                ; Was previous zone already 2?
    BTFSC       STATUS, Z           ; Z=1 means same zone - skip config
    GOTO        Zone2_LED

    ; Zone changed TO 2: configure Timer2 for 500 Hz and reset counters.
    BANKSEL     PREV_ZONE
    MOVLW       d'2'
    MOVWF       PREV_ZONE

    BANKSEL     BUZZ_SEC_CNT
    CLRF        BUZZ_SEC_CNT        ; Reset second counter
    CLRF        ZONE2_MIN_CNT       ; Reset minute counter
    CLRF        BEEP_ACTIVE         ; Start with beep inactive

    ; Sync the edge-detection variable to the current toggle value.
    ; Without this, a false "tick" could fire immediately on entry.
    BANKSEL     BUZZ_PREV_TOG
    MOVF        TIMER_TOGGLE_BUZZER, W
    MOVWF       BUZZ_PREV_TOG

    ; Configure Timer2 for 500 Hz: 1:8 prescaler, T2PR=249.
    BANKSEL     T2CON
    BCF         T2CON, 7            ; Stop Timer2 before changing period
    BANKSEL     TMR2
    CLRF        TMR2                ; Reset count to prevent partial period
    BANKSEL     T2CON
    MOVLW       b'00110000'         ; Bits 6-4 = 011 = 1:8 prescaler
    MOVWF       T2CON
    BANKSEL     T2PR
    MOVLW       D'249'              ; Period for 500 Hz
    MOVWF       T2PR
    BANKSEL     CCPR1H
    MOVLW       0x01                ; 50% duty cycle high byte
    MOVWF       CCPR1H
    MOVLW       0xF4                ; 50% duty cycle low byte
    MOVWF       CCPR1L
    BANKSEL     T2CON
    BSF         T2CON, 7            ; Restart Timer2

Zone2_LED
    ; Blink LED every 1 second using the TIMER_TOGGLE_BUZZER flag.
    BANKSEL     TIMER_TOGGLE_BUZZER
    BTFSS       TIMER_TOGGLE_BUZZER, 0
    GOTO        Zone2_LED_OFF
    BANKSEL     LATB
    BSF         LATB, 5             ; RB5 ON
    GOTO        Zone2_Tick_Check
Zone2_LED_OFF
    BANKSEL     LATB
    BCF         LATB, 5             ; RB5 OFF

Zone2_Tick_Check
    ; Detect a 1-second tick by comparing current toggle against stored.
    ; XOR produces non-zero only when the values differ (i.e., toggle changed).
    BANKSEL     BUZZ_PREV_TOG
    MOVF        TIMER_TOGGLE_BUZZER, W
    XORWF       BUZZ_PREV_TOG, W    ; W = 0 if no change, non-zero if changed
    BTFSC       STATUS, Z           ; Z=1 means no change (no tick)
    GOTO        Zone2_Apply_State   ; No new tick - apply current beep state

    ; New tick detected: update BUZZ_PREV_TOG to current value.
    BANKSEL     BUZZ_PREV_TOG
    MOVF        TIMER_TOGGLE_BUZZER, W
    MOVWF       BUZZ_PREV_TOG

    ; If a beep is already active this second, end it now.
    BANKSEL     BEEP_ACTIVE
    BTFSC       BEEP_ACTIVE, 0      ; Skip if BEEP_ACTIVE = 0 (not beeping)
    GOTO        Zone2_End_Beep

                ; Count seconds; when 60 seconds elapsed, a full minute has passed.
    BANKSEL     BUZZ_SEC_CNT
    INCF        BUZZ_SEC_CNT, F     ; Increment second counter
    MOVLW       d'60'
    SUBWF       BUZZ_SEC_CNT, W     ; W = BUZZ_SEC_CNT - 60
    BTFSS       STATUS, C           ; C=1 means >= 60 seconds
    GOTO        Zone2_Apply_State   ; Not yet a full minute

    BANKSEL     BUZZ_SEC_CNT
    CLRF        BUZZ_SEC_CNT        ; Reset second counter

    ; Count minutes; beep when 15 minutes have elapsed.
    BANKSEL     ZONE2_MIN_CNT
    INCF        ZONE2_MIN_CNT, F
    MOVLW       d'15'
    SUBWF       ZONE2_MIN_CNT, W    ; W = ZONE2_MIN_CNT - 15
    BTFSS       STATUS, C           ; C=1 means >= 15 minutes
    GOTO        Zone2_Apply_State   ; Not yet 15 minutes

                ; 15 minutes reached: reset minute counter and trigger a 1-second beep.
    BANKSEL     ZONE2_MIN_CNT
    CLRF        ZONE2_MIN_CNT
    BANKSEL     BEEP_ACTIVE
    BSF         BEEP_ACTIVE, 0      ; Start the 1-second beep
    GOTO        Zone2_Apply_State

Zone2_End_Beep
    BANKSEL     BEEP_ACTIVE
    BCF         BEEP_ACTIVE, 0      ; End the 1-second beep

Zone2_Apply_State
    ; Turn buzzer on or off depending on whether we are in the beep window.
    BANKSEL     BEEP_ACTIVE
    BTFSS       BEEP_ACTIVE, 0      ; Skip if BEEP_ACTIVE=1 (beeping)
    GOTO        buzz_off
    GOTO        buzz_on

; ==============================================================================
; Zone_3_Alarm_Control
;1000 Hz tone for 1 second every 5 minutes.
; LED blinks at 0.5-second rate (uses TIMER_TOGGLE_HALFSEC for faster blink).
; ==============================================================================
Zone_3_Alarm_Control
                ; Skip reconfiguration if already in Zone 3.
    BANKSEL     PREV_ZONE
    MOVF        PREV_ZONE, W
    XORLW       d'3'
    BTFSC       STATUS, Z           ; Z=1 means same zone
    GOTO        Zone3_LED

                ; Zone 3: configure 1000 Hz and reset counters.
    BANKSEL     PREV_ZONE
    MOVLW       d'3'
    MOVWF       PREV_ZONE

    BANKSEL     BUZZ_SEC_CNT
    CLRF        BUZZ_SEC_CNT
    CLRF        ZONE3_MIN_CNT
    CLRF        BEEP_ACTIVE

                ; Sync edge detection variable.
    BANKSEL     BUZZ_PREV_TOG
    MOVF        TIMER_TOGGLE_BUZZER, W
    MOVWF       BUZZ_PREV_TOG

                ; Configure Timer2 for 1000 Hz: 1:4 prescaler, T2PR=249.
    BANKSEL     T2CON
    BCF         T2CON, 7            ; Stop Timer2
    BANKSEL     TMR2
    CLRF        TMR2
    BANKSEL     T2CON
    MOVLW       b'00100000'         ; Bits 6-4 = 010 = 1:4 prescaler
    MOVWF       T2CON
    BANKSEL     T2PR
    MOVLW       D'249'              ; Period for 1000 Hz
    MOVWF       T2PR
    BANKSEL     CCPR1H
    MOVLW       0x01                ; 50% duty cycle
    MOVWF       CCPR1H
    MOVLW       0xF4
    MOVWF       CCPR1L
    BANKSEL     T2CON
    BSF         T2CON, 7            ; Restart Timer2

Zone3_LED
    ; Blink LED every 0.5 seconds using the faster TIMER_TOGGLE_HALFSEC flag.
    BANKSEL     TIMER_TOGGLE_HALFSEC
    BTFSS       TIMER_TOGGLE_HALFSEC, 0
    GOTO        Zone3_LED_OFF
    BANKSEL     LATB
    BSF         LATB, 5             ; RB5 ON
    GOTO        Zone3_Tick_Check
Zone3_LED_OFF
    BANKSEL     LATB
    BCF         LATB, 5             ; RB5 OFF

Zone3_Tick_Check
    ; Same 1-second edge detection as Zone 2; re-uses BUZZ_PREV_TOG.
    BANKSEL     BUZZ_PREV_TOG
    MOVF        TIMER_TOGGLE_BUZZER, W
    XORWF       BUZZ_PREV_TOG, W
    BTFSC       STATUS, Z           ; Z=1 = no new tick
    GOTO        Zone3_Apply_State

    BANKSEL     BUZZ_PREV_TOG
    MOVF        TIMER_TOGGLE_BUZZER, W
    MOVWF       BUZZ_PREV_TOG

    BANKSEL     BEEP_ACTIVE
    BTFSC       BEEP_ACTIVE, 0
    GOTO        Zone3_End_Beep

    ; Count seconds; beep every 5 minutes (300 seconds).
    BANKSEL     BUZZ_SEC_CNT
    INCF        BUZZ_SEC_CNT, F
    MOVLW       d'60'
    SUBWF       BUZZ_SEC_CNT, W
    BTFSS       STATUS, C
    GOTO        Zone3_Apply_State

    BANKSEL     BUZZ_SEC_CNT
    CLRF        BUZZ_SEC_CNT

    ; Count minutes; beep at every 5-minute boundary.
    BANKSEL     ZONE3_MIN_CNT
    INCF        ZONE3_MIN_CNT, F
    MOVLW       d'5'
    SUBWF       ZONE3_MIN_CNT, W
    BTFSS       STATUS, C
    GOTO        Zone3_Apply_State

    BANKSEL     ZONE3_MIN_CNT
    CLRF        ZONE3_MIN_CNT
    BANKSEL     BEEP_ACTIVE
    BSF         BEEP_ACTIVE, 0
    GOTO        Zone3_Apply_State

Zone3_End_Beep
    BANKSEL     BEEP_ACTIVE
    BCF         BEEP_ACTIVE, 0

Zone3_Apply_State
    BANKSEL     BEEP_ACTIVE
    BTFSS       BEEP_ACTIVE, 0
    GOTO        buzz_off
    GOTO        buzz_on

; ==============================================================================
; Zone_4_Alarm_Control
; 2000 Hz CONTINUOUS tone.  LED steady ON.
; RE1 (active LOW) silences the alarm and resets ZONE to 1.
; ==============================================================================
Zone_4_Alarm_Control
    ; LED steady ON for Zone 4 (no blinking).
    BANKSEL     LATB
    BSF         LATB, 5             ; RB5 ON

    ; Check RE1 for a silence request (active LOW: pressed = 0).
    BANKSEL     PORTE
    BTFSC       PORTE, 1            ; Skip if LOW (pressed)
    GOTO        Zone4_Config        ; Not pressed - go to alarm config

    ; RE1 is LOW: debounce to confirm genuine press.
    CALL        Delay_10milli
    BANKSEL     PORTE
    BTFSC       PORTE, 1            ; Still LOW after debounce?
    RETURN                          ; Went HIGH = noise spike, ignore

    ; Confirmed press: wait for RE1 to be released before silencing.
release_wait
    BANKSEL     PORTE
    BTFSS       PORTE, 1            ; Skip if HIGH (released)
    GOTO        release_wait
    CALL        Delay_10milli       ; Post-release debounce
    GOTO        alarm_silence

Zone4_Config
                ; Only reconfigure Timer2 on the first call in Zone 4.
    BANKSEL     PREV_ZONE
    MOVF        PREV_ZONE, W
    XORLW       d'4'                ; Was previous zone already 4?
    BTFSC       STATUS, Z           ; Z=1 = already Zone 4, skip reconfig
    GOTO        Zone4_On

    ; Zone just changed TO 4: configure 2000 Hz continuous.
    BANKSEL     PREV_ZONE
    MOVLW       d'4'
    MOVWF       PREV_ZONE

    ; Configure Timer2 for 2000 Hz: 1:4 prescaler, T2PR=124.
    BANKSEL     T2CON
    BCF         T2CON, 7
    BANKSEL     TMR2
    CLRF        TMR2
    BANKSEL     T2CON
    MOVLW       b'00100000'         ; 1:4 prescaler
    MOVWF       T2CON
    BANKSEL     T2PR
    MOVLW       D'124'              ; Period for 2000 Hz
    MOVWF       T2PR
    BANKSEL     CCPR1H
    MOVLW       0x00                ; 50% duty cycle
    MOVWF       CCPR1H
    MOVLW       0xFA
    MOVWF       CCPR1L
    BANKSEL     T2CON
    BSF         T2CON, 7

Zone4_On
    GOTO        buzz_on             ; Continuous tone

; ==============================================================================
; buzz_on : Enable Timer2 and CCP1 to produce PWM output on RC2
; ==============================================================================
buzz_on
    BANKSEL     T2CON
    BSF         T2CON, 7            ; Timer2 ON
    BANKSEL     CCP1CON
    BSF         CCP1CON, 7          ; CCP1 output enabled
    RETURN

; ==============================================================================
; buzz_off : Disable Timer2 and CCP1; force RC2 LOW to guarantee silence
; ==============================================================================
buzz_off
    BANKSEL     T2CON
    BCF         T2CON, 7            ; Timer2 OFF
    BANKSEL     CCP1CON
    BCF         CCP1CON, 7          ; CCP1 output disabled
    BANKSEL     LATC
    BCF         LATC, 2             ; Drive RC2 LOW - no partial cycle noise
    RETURN

; ==============================================================================
; alarm_silence : Silence Zone 4 alarm and force zone back to 1
; Called after a confirmed RE1 press.  Overrides ZONE and PREV_ZONE so
; process_zones immediately enters Zone_1_Alarm_Control on the next pass.
; DETERMINE_ZONE will go back to the correct zone on the next RTC tick.
; ==============================================================================
alarm_silence
    CALL        buzz_off
    BANKSEL     ZONE
    MOVLW       0x01
    MOVWF       ZONE                ; Force Zone 1 until next RTC tick
    BANKSEL     PREV_ZONE
    MOVLW       d'1'
    MOVWF       PREV_ZONE           ; Keep PREV_ZONE in sync
    RETURN
