; ==============================================================================
; FILE    : button.inc
; PROJECT : Hydration Monitoring System
; AUTHOR  : Jonathan Ramsundar
;
; DESCRIPTION
; -----------
; Button input handling and hydration timestamp capture module.
; Manages all interactions with the RE0 hydration button:
;   - Debounces the raw signal to reject mechanical contact bounce.
;   - Classifies the press as short (<1 s) or long (>=1 s hold).
;   - Short press: records the drink event and saves recovery data.
;   - Long press : enters zone threshold Setting Mode.
;
; BUTTON POLARITY
;   RE0 : active-HIGH  (pressed = HIGH, released = LOW)
;
; DEBOUNCE 
; -----------------
; wait 10 ms after detecting HIGH, then re-read.  If still HIGH,
; the press is genuine.  If LOW, it was noise.
;
; HOLD-DETECTION STRATEGY
; -----------------------
; A 100-iteration loop, each iteration calling Delay_10milli (10 ms), gives
; a total of 1000 ms.  If RE0 goes LOW within the loop, it is a short press.
; If RE0 is still HIGH when the loop expires, it is a long press.
; ==============================================================================

; ------------------------------------------------------------------------------
; BUTTON_PRESS
;  Check_Button called in main.asm when RE0 is detected HIGH.
; Debounces, times the hold, and dispatches to SHORTPRESS or SETTING_MODE.
; ------------------------------------------------------------------------------
BUTTON_PRESS
    ; Step 1: Debounce - wait 10 ms and re-check RE0.
    CALL        Delay_10milli
    BANKSEL     PORTE
    BTFSS       PORTE, 0            ; Skip if still HIGH (genuine press)
    RETURN                          ; Went LOW: was noise, exit immediately

    ; Step 2: Start 1-second hold timer.
    ; 100 iterations * 10 ms/iteration = 1000 ms total.
    MOVLW       d'100'
    BANKSEL     LOOP_COUNT
    MOVWF       LOOP_COUNT

Check_hold
    ; Sample RE0 every 10 ms.
    CALL        Delay_10milli
    BANKSEL     PORTE
    BTFSS       PORTE, 0            ; Skip if HIGH (still held)
    GOTO        SHORTPRESS          ; Went LOW: released before 1 s

    ; Decrement counter; if it reaches zero, 1 second has elapsed.
    BANKSEL     LOOP_COUNT
    DECFSZ      LOOP_COUNT, F       ; Skip next instruction when zero
    GOTO        Check_hold          ; Not yet 1 second: keep counting

    ; RE0 held for a full second: enter zone threshold Setting Mode.
    CALL        SETTING_MODE        ; Blocking call; returns when mode exits

Wait_Release
    ; Block until RE0 is fully released before returning to MAIN_LOOP.
    ; This prevents the button release from triggering another action.
    BANKSEL     PORTE
    BTFSC       PORTE, 0            ; Skip if LOW (released)
    GOTO        Wait_Release        ; Still HIGH: keep waiting
    RETURN

; ------------------------------------------------------------------------------
; SHORTPRESS
; Handles a confirmed short press (released before 1 second).
; Records the drink event, saves power-loss recovery data, and waits for release.
; ------------------------------------------------------------------------------
SHORTPRESS
    ; Capture current RTC time as the new drink timestamp (T_L).
    ; This updates hour_timestamp, minute_timestamp, second_timestamp,
    ; and rebuilds T_L_LO/T_L_HI via UPDATE_T_L.
    CALL        SET_FIXED_TIMESTAMP

                ; Log an 8-byte compliance record to the EEPROM circular buffer.
                ; Stores the timestamp plus zone-time statistics for this cycle.
    CALL        LOG_HYDRATION_RECORD

                ; Persist the drink timestamp to the dedicated recovery slot
                ; (EEPROM addresses 0x01-0x04) so it survives a power loss.
    CALL        SAVE_RECOVERY_SLOT

    GOTO        Wait_Release        ; Wait for button to be released

; ------------------------------------------------------------------------------
; SET_FIXED_TIMESTAMP
; Captures the current decoded RTC time into the three timestamp registers,
; then rebuilds T_L (last-press time as total minutes since midnight).
; Called at startup and on every short press event.
; ------------------------------------------------------------------------------
SET_FIXED_TIMESTAMP
    ; Copy current decoded hours into the hour timestamp register.
    BANKSEL     hour_timestamp
    MOVF        decimal_hours, W
    MOVWF       hour_timestamp

    ; Copy current decoded minutes into the minute timestamp register.
    BANKSEL     minute_timestamp
    MOVF        decimal_minutes, W
    MOVWF       minute_timestamp

    ; Copy current decoded seconds into the second timestamp register.
    ; Used by PREPARE_DISPLAY to calculate the seconds component of
    ; the countdown without a visible jump once per minute.
    BANKSEL     second_timestamp
    MOVF        decimal_seconds, W
    MOVWF       second_timestamp

    ; Rebuild T_L = (hour_timestamp * 60) + minute_timestamp in 16-bit.
    ; GET_ELAPSED_TIME subtracts T_L from T_NOW to produce elapsed minutes.
    CALL        UPDATE_T_L
    RETURN

; ------------------------------------------------------------------------------
; Wait_For_Button
; Blocking wait until RE0 goes HIGH (user presses the button).
; ------------------------------------------------------------------------------
Wait_For_Button
    BANKSEL     PORTE
    BTFSS       PORTE, 0            ; Skip if HIGH (pressed)
    GOTO        Wait_For_Button     ; Still LOW: keep waiting
    RETURN
