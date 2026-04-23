; ==============================================================================
; FILE    : SettingMode.inc
; PROJECT : Hydration Monitoring System
; AUTHOR  : Jonathan Ramsundar
;
; DESCRIPTION
; -----------
; zone  configuration mode.
; Entered via a long press (~1 second) on RE0 from MAIN_LOOP.
; The user sets end-boundaries (in minutes) for all four zones sequentially.
;
; BUTTON POLARITY IN THIS MODE
;   RE0 : active-HIGH  (press=HIGH, release=LOW) -- INCREMENT
;   RE1 : active-LOW   (press=LOW,  release=HIGH) -- DECREMENT / CONFIRM / RESET
;
; CONTROL ACTIONS
;   RE0 single press   : increment current zone threshold by 1 minute
;   RE1 short (<1 s)   : decrement current zone threshold by 1 minute
;   RE1 medium (1-2 s) : confirm zone, advance to next (Z1->Z2->Z3->Z4->exit)
;   RE1 long  (>2 s)   : reset ALL thresholds to factory defaults and exit
;
; DISPLAY FORMAT  (6 digits: HH MM SS where SS is always 00)
;   SET_ZONE minutes are converted to hours and minutes for readability.
;   e.g. 90 minutes is shown as  0 1 3 0 0 0  (1 hour 30 minutes)
;
; THREE-TIER TIMING DETECTION
;   Stage 1 loop: 100 * 10ms = 1 second.
;     Released during Stage 1 = short press (decrement).
;   Stage 2 loop: another 100 * 10ms = 1 second (2 s total).
;     Released during Stage 2 = zone advance/confirm.
;   Still held after Stage 2 = factory reset.
; ==============================================================================

SETTING_MODE
    ; RE0 was held 1 second
    CALL        Wait_Release_RE0_Settings

    ; Initialise editing state: start at Zone 1, working value = 0 minutes.
    BANKSEL     SET_ZONE
    CLRF        SET_ZONE            ; Working threshold starts at 0
    MOVLW       d'1'
    BANKSEL     ZONE_SETTING_IDX
    MOVWF       ZONE_SETTING_IDX    ; Begin editing Zone 1

; Main editing loop: display threshold value, poll both buttons.
SETTING_ZONE_LOOP
    ; Update display to show SET_ZONE converted to HH:MM:00.
    CALL        LOAD_SEGMENTS_ZONE

    ; RE0 pressed (HIGH)? Increment threshold by 1 minute.
    BANKSEL     PORTE
    BTFSC       PORTE, 0            ; Skip if LOW (not pressed)
    CALL        Increment_Zone_Val  ; Pressed: +1 min and wait for release

    ; RE1 pressed (LOW)? Detect any press.
    BANKSEL     PORTE
    BTFSC       PORTE, 1            ; Skip if LOW (pressed)
    GOTO        SETTING_ZONE_LOOP   ; HIGH = not pressed: loop again

    ; RE1 is LOW: debounce.
    CALL        Delay_10milli
    BANKSEL     PORTE
    BTFSC       PORTE, 1            ; Still LOW after debounce?
    GOTO        SETTING_ZONE_LOOP   ; Went HIGH = bounce, ignore

    ; Stage 1: count up to 1 second while RE1 is held.
    MOVLW       d'100'
    BANKSEL     LOOP_COUNT
    MOVWF       LOOP_COUNT

Zone_Stage1_Loop
    BANKSEL     PORTE
    BTFSC       PORTE, 1            ; Skip if LOW (still held)
    GOTO        Zone_Short_Press    ; Went HIGH: released before 1 s
    CALL        Delay_10milli
    BANKSEL     LOOP_COUNT
    DECFSZ      LOOP_COUNT, F
    GOTO        Zone_Stage1_Loop

    ; Stage 2: count another second (total 2 s) while RE1 is still held.
    MOVLW       d'100'
    BANKSEL     LOOP_COUNT
    MOVWF       LOOP_COUNT

Zone_Stage2_Loop
    BANKSEL     PORTE
    BTFSC       PORTE, 1
    GOTO        Zone_Advance        ; Released between 1-2 s: confirm zone
    CALL        Delay_10milli
    BANKSEL     LOOP_COUNT
    DECFSZ      LOOP_COUNT, F
    GOTO        Zone_Stage2_Loop

    ; Still held after 2 s: factory reset all zones.
    CALL        Wait_Release_Zone
    GOTO        RESET_ZONE_DEFAULTS

; Short press: decrement threshold by 1 minute.
Zone_Short_Press
    CALL        Decrement_Zone_Val
    CALL        Wait_Release_Zone
    GOTO        SETTING_ZONE_LOOP

; Zone advance: save current zone threshold and move to the next zone.
Zone_Advance
    CALL        Wait_Release_Zone

    ; Test which zone was just confirmed.
    BANKSEL     ZONE_SETTING_IDX
    MOVF        ZONE_SETTING_IDX, W
    XORLW       d'1'
    BTFSC       STATUS, Z
    GOTO        Confirm_Zone1

    BANKSEL     ZONE_SETTING_IDX
    MOVF        ZONE_SETTING_IDX, W
    XORLW       d'2'
    BTFSC       STATUS, Z
    GOTO        Confirm_Zone2

    BANKSEL     ZONE_SETTING_IDX
    MOVF        ZONE_SETTING_IDX, W
    XORLW       d'3'
    BTFSC       STATUS, Z
    GOTO        Confirm_Zone3

    ; Zone 4 confirmed: save and exit Setting Mode.
    BANKSEL     SET_ZONE
    MOVF        SET_ZONE, W
    BANKSEL     ZONE4_THRESH
    MOVWF       ZONE4_THRESH
    RETURN                          ; Return to BUTTON_PRESS / MAIN_LOOP

Confirm_Zone1
    BANKSEL     SET_ZONE
    MOVF        SET_ZONE, W
    BANKSEL     ZONE1_THRESH
    MOVWF       ZONE1_THRESH        ; Save Zone 1 threshold
    BANKSEL     SET_ZONE
    CLRF        SET_ZONE            ; Zone 2 editing starts from 0
    MOVLW       d'2'
    BANKSEL     ZONE_SETTING_IDX
    MOVWF       ZONE_SETTING_IDX
    GOTO        SETTING_ZONE_LOOP

Confirm_Zone2
    BANKSEL     SET_ZONE
    MOVF        SET_ZONE, W
    BANKSEL     ZONE2_THRESH
    MOVWF       ZONE2_THRESH
    BANKSEL     SET_ZONE
    CLRF        SET_ZONE
    MOVLW       d'3'
    BANKSEL     ZONE_SETTING_IDX
    MOVWF       ZONE_SETTING_IDX
    GOTO        SETTING_ZONE_LOOP

Confirm_Zone3
    BANKSEL     SET_ZONE
    MOVF        SET_ZONE, W
    BANKSEL     ZONE3_THRESH
    MOVWF       ZONE3_THRESH
    BANKSEL     SET_ZONE
    CLRF        SET_ZONE
    MOVLW       d'4'
    BANKSEL     ZONE_SETTING_IDX
    MOVWF       ZONE_SETTING_IDX
    GOTO        SETTING_ZONE_LOOP

; Factory reset: restore all four zone thresholds to their default values.
RESET_ZONE_DEFAULTS
    MOVLW       d'60'
    BANKSEL     ZONE1_THRESH
    MOVWF       ZONE1_THRESH        ; Zone 1 default = 60 min
    MOVLW       d'180'
    BANKSEL     ZONE2_THRESH
    MOVWF       ZONE2_THRESH        ; Zone 2 default = 180 min
    MOVLW       d'240'
    BANKSEL     ZONE3_THRESH
    MOVWF       ZONE3_THRESH        ; Zone 3 default = 240 min
    MOVLW       d'255'
    BANKSEL     ZONE4_THRESH
    MOVWF       ZONE4_THRESH        ; Zone 4 default = 255 min
    RETURN

; Increment SET_ZONE by 1 minute; wraps  255->0.
; Waits for RE0 to be released so each press advances by exactly 1.
Increment_Zone_Val
    BANKSEL     SET_ZONE
    INCF        SET_ZONE, F
    CALL        Wait_Release_RE0_Settings
    RETURN

; Decrement SET_ZONE by 1 minute; wraps naturally 0->255.
Decrement_Zone_Val
    BANKSEL     SET_ZONE
    DECF        SET_ZONE, F
    RETURN

; Wait for RE0 to be released (active-HIGH: release = LOW).
Wait_Release_RE0_Settings
    BANKSEL     PORTE
    BTFSC       PORTE, 0            ; Skip if LOW (released)
    GOTO        Wait_Release_RE0_Settings
    RETURN

; Wait for RE1 to be released (active-LOW: release = HIGH).
Wait_Release_Zone
    BANKSEL     PORTE
    BTFSS       PORTE, 1            ; Skip if HIGH (released)
    GOTO        Wait_Release_Zone
    RETURN

; ------------------------------------------------------------------------------
; LOAD_SEGMENTS_ZONE
; Converts SET_ZONE (0-255 minutes) into HH:MM:00 and writes Seg0-Seg5.
; Saves result to DISP_HH/DISP_MM first so GET_TENS/GET_UNITS can reuse
; DIV_TEMP/DIV_CNT without corrupting the division result.
; ------------------------------------------------------------------------------
LOAD_SEGMENTS_ZONE
    ; Divide SET_ZONE by 60 to get HH (whole hours) and MM (remainder).
    BANKSEL     SET_ZONE
    MOVF        SET_ZONE, W
    BANKSEL     DIV_TEMP
    MOVWF       DIV_TEMP
    BANKSEL     DIV_CNT
    CLRF        DIV_CNT

Zone_HH_Loop
    MOVLW       d'60'
    BANKSEL     DIV_TEMP
    SUBWF       DIV_TEMP, W
    BTFSS       STATUS, C           ; C=0 = DIV_TEMP < 60 (done)
    GOTO        Zone_HH_Done
    MOVWF       DIV_TEMP
    BANKSEL     DIV_CNT
    INCF        DIV_CNT, F
    GOTO        Zone_HH_Loop

Zone_HH_Done
    ; Save hours and minutes before calling digit helpers (they reuse DIV_TEMP).
    BANKSEL     DIV_CNT
    MOVF        DIV_CNT, W
    BANKSEL     DISP_HH
    MOVWF       DISP_HH

    BANKSEL     DIV_TEMP
    MOVF        DIV_TEMP, W
    BANKSEL     DISP_MM
    MOVWF       DISP_MM

    BANKSEL     DISP_HH
    MOVF        DISP_HH, W
    CALL        GET_TENS
    CALL        seglookup
    BANKSEL     Seg0
    MOVWF       Seg0

    BANKSEL     DISP_HH
    MOVF        DISP_HH, W
    CALL        GET_UNITS
    CALL        seglookup
    BANKSEL     Seg1
    MOVWF       Seg1

    BANKSEL     DISP_MM
    MOVF        DISP_MM, W
    CALL        GET_TENS
    CALL        seglookup
    BANKSEL     Seg2
    MOVWF       Seg2

    BANKSEL     DISP_MM
    MOVF        DISP_MM, W
    CALL        GET_UNITS
    CALL        seglookup
    BANKSEL     Seg3
    MOVWF       Seg3

    ; Seg4 and Seg5 always show '0' (seconds placeholder).
    MOVLW       d'0'
    CALL        seglookup
    BANKSEL     Seg4
    MOVWF       Seg4
    BANKSEL     Seg5
    MOVWF       Seg5
    RETURN
