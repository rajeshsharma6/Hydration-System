; ==============================================================================
; FILE    : checkingzone.inc
; PROJECT : Hydration Monitoring System
; AUTHOR  : Jonathan Ramsundar
; DESCRIPTION
; -----------
; Zone determination, countdown calculation, and 7-segment segment loading.
;
; DETERMINE_ZONE  - maps ELAPSED_LO/HI (minutes) to zone 1-4 using threshold
;                   comparisons and computes REMAINING (minutes to next boundary).
; PREPARE_DISPLAY - converts REMAINING into HH:MM:SS countdown values.
; LOAD_SEGMENTS   - maps HH:MM:SS to 7-segment patterns in Seg0-Seg5.
; GET_TENS        - extracts the tens digit from a value 0-99.
; GET_UNITS       - extracts the units digit from a value 0-99.
;
; COMPARISON 
; ---------------------------------------------------
;Comparison is done by subtraction and reading the Carry (C) flag:
;   SUBWF f,W  computes  W = f - W
;   If f < W  : the subtraction borrows -> C = 0
;   If f >= W : no borrow              -> C = 1
; So "BTFSS STATUS,C / GOTO less_than" is the pattern for "branch if f < W".
;
; -----------------------------------------------
; Let DS = decimal_seconds (current), ST = second_timestamp (at last press).;
;   DS > ST : We have passed the press-second in this RTC minute.
;             elapsed_ss = DS - ST
;             SS = 60 - elapsed_ss  (flip to countdown)
;             Borrow 1 minute from DISP_MM to compensate.
;
;   DS = ST : Exact anniversary of the press-second.
;             SS = 0, no borrow.  Display REMAINING:00.
;
;   DS < ST : We have NOT yet crossed the press-second in this minute.
;             SS = ST - DS  (already a countdown from ST)
;             No borrow needed because REMAINING is still the correct minute count.

; NOTE: ZONE_SEC_CNT (0x5B) and UPDATE_ZONE_TRACKING are defined in eeprom2.inc.
; Call UPDATE_ZONE_TRACKING once per second from MAIN_LOOP after DETERMINE_ZONE.

; ------------------------------------------------------------------------------
; DETERMINE_ZONE
; Classifies elapsed time into zone 1-4 and computes remaining minutes.
; Input  : ELAPSED_LO / ELAPSED_HI (16-bit minutes), ZONEx_THRESH registers
; Output : ZONE (1-4), REMAINING (minutes to next zone boundary; 0 in Zone 4)
; ------------------------------------------------------------------------------
DETERMINE_ZONE
    ; If ELAPSED_HI > 0 then elapsed > 255 minutes: always Zone 4.
    BANKSEL     ELAPSED_HI
    MOVF        ELAPSED_HI, F       ; Move to itself to set the Z flag
    BTFSS       STATUS, Z           ; Z=1 means ELAPSED_HI == 0
    GOTO        Set_Zone4           ; Non-zero high byte = Zone 4

    ; Zone 1 test: ELAPSED_LO < ZONE1_THRESH (default 60 min)
    BANKSEL     ZONE1_THRESH
    MOVF        ZONE1_THRESH, W     ; W = threshold
    BANKSEL     ELAPSED_LO
    SUBWF       ELAPSED_LO, W       ; W = ELAPSED_LO - ZONE1_THRESH
    BTFSS       STATUS, C           ; C=0 means ELAPSED < threshold
    GOTO        Set_Zone1

    ; Zone 2 test: ELAPSED_LO < ZONE2_THRESH (default 180 min)
    BANKSEL     ZONE2_THRESH
    MOVF        ZONE2_THRESH, W
    BANKSEL     ELAPSED_LO
    SUBWF       ELAPSED_LO, W
    BTFSS       STATUS, C
    GOTO        Set_Zone2

    ; Zone 3 test: ELAPSED_LO < ZONE3_THRESH (default 240 min)
    BANKSEL     ZONE3_THRESH
    MOVF        ZONE3_THRESH, W
    BANKSEL     ELAPSED_LO
    SUBWF       ELAPSED_LO, W
    BTFSS       STATUS, C
    GOTO        Set_Zone3
    ; Fall through to Zone 4 if all thresholds exceeded

Set_Zone4
    BANKSEL     ZONE
    MOVLW       0x04
    MOVWF       ZONE
    BANKSEL     REMAINING
    CLRF        REMAINING           ; No countdown in Zone 4
    RETURN

Set_Zone1
    BANKSEL     ZONE
    MOVLW       0x01
    MOVWF       ZONE
    ; REMAINING = ZONE1_THRESH - ELAPSED_LO (minutes left in Zone 1)
    BANKSEL     ELAPSED_LO
    MOVF        ELAPSED_LO, W
    BANKSEL     ZONE1_THRESH
    SUBWF       ZONE1_THRESH, W     ; W = threshold - elapsed
    BANKSEL     REMAINING
    MOVWF       REMAINING
    RETURN

Set_Zone2
    BANKSEL     ZONE
    MOVLW       0x02
    MOVWF       ZONE
    BANKSEL     ELAPSED_LO
    MOVF        ELAPSED_LO, W
    BANKSEL     ZONE2_THRESH
    SUBWF       ZONE2_THRESH, W
    BANKSEL     REMAINING
    MOVWF       REMAINING
    RETURN

Set_Zone3
    BANKSEL     ZONE
    MOVLW       0x03
    MOVWF       ZONE
    BANKSEL     ELAPSED_LO
    MOVF        ELAPSED_LO, W
    BANKSEL     ZONE3_THRESH
    SUBWF       ZONE3_THRESH, W
    BANKSEL     REMAINING
    MOVWF       REMAINING
    RETURN

; ------------------------------------------------------------------------------
; PREPARE_DISPLAY
; Converts REMAINING minutes into HH, MM, SS countdown components.
; Input  : ZONE, REMAINING, decimal_seconds, second_timestamp
; Output : DISP_HH, DISP_MM, DISP_SS
; ------------------------------------------------------------------------------
PREPARE_DISPLAY
    ; Zone 4: no countdown to prepare (display will show dashes).
    BANKSEL     ZONE
    MOVF        ZONE, W
    XORLW       0x04
    BTFSC       STATUS, Z           ; Z=1 means Zone 4
    RETURN

    ; --- HH = REMAINING / 60 (integer division by repeated subtraction) ---
    BANKSEL     REMAINING
    MOVF        REMAINING, W
    BANKSEL     DIV_TEMP
    MOVWF       DIV_TEMP            ; Working copy of remaining minutes
    BANKSEL     DIV_CNT
    CLRF        DIV_CNT             ; Hour accumulator starts at 0

HH_Loop
    BANKSEL     DIV_TEMP
    MOVLW       d'60'
    SUBWF       DIV_TEMP, W         ; W = DIV_TEMP - 60
    BTFSS       STATUS, C           ; C=0 means DIV_TEMP < 60 (done)
    GOTO        HH_Done
    MOVWF       DIV_TEMP            ; Store remainder
    BANKSEL     DIV_CNT
    INCF        DIV_CNT, F          ; One more whole hour
    GOTO        HH_Loop

HH_Done
    BANKSEL     DIV_CNT
    MOVF        DIV_CNT, W
    BANKSEL     DISP_HH
    MOVWF       DISP_HH             ; Hours component

    ; --- MM = DIV_TEMP
    BANKSEL     DIV_TEMP
    MOVF        DIV_TEMP, W
    BANKSEL     DISP_MM
    MOVWF       DISP_MM             ; Minutes component

    ; --- SS : three-case countdown formula 
    ; Compute W = decimal_seconds - second_timestamp
    BANKSEL     second_timestamp
    MOVF        second_timestamp, W ; W = ST
    BANKSEL     decimal_seconds
    SUBWF       decimal_seconds, W  ; W = DS - ST

    BTFSS       STATUS, C           ; C=0 means DS < ST
    GOTO        DS_Before_ST

    ; DS >= ST: check for exact equality
    BTFSC       STATUS, Z           ; Z=1 means DS == ST
    GOTO        DS_Equal_ST

    ; DS > ST: SS = 60 - (DS - ST); borrow 1 minute from MM
    SUBLW       d'60'               ; W = 60 - (DS - ST)
    BANKSEL     DISP_SS
    MOVWF       DISP_SS
    GOTO        Decrement_MM

DS_Equal_ST
    ; Exact anniversary: SS = 0, no borrow needed
    BANKSEL     DISP_SS
    CLRF        DISP_SS
    GOTO        SS_Done

DS_Before_ST
    ; DS < ST: SS = ST - DS; no borrow (REMAINING is still correct)
    ; W currently holds DS - ST (negative, in two's complement).
    ; Negate: 0 - W = ST - DS.
    SUBLW       d'0'                ; W = 0 - W = ST - DS
    BANKSEL     DISP_SS
    MOVWF       DISP_SS
    GOTO        SS_Done             ; DISP_MM stays unchanged

Decrement_MM
    ; Borrow 1 minute from DISP_MM to account for the seconds correction.
    BANKSEL     DISP_MM
    MOVF        DISP_MM, W
    BTFSC       STATUS, Z           ; Z=1 means DISP_MM == 0 (must borrow from HH)
    GOTO        Borrow_From_HH
    DECF        DISP_MM, F          ; DISP_MM -= 1
    GOTO        SS_Done

Borrow_From_HH
    MOVLW       d'59'
    BANKSEL     DISP_MM
    MOVWF       DISP_MM             ; Wrap MM to 59
    BANKSEL     DISP_HH
    DECF        DISP_HH, F          ; Borrow 1 hour

SS_Done
    RETURN

; ------------------------------------------------------------------------------
; LOAD_SEGMENTS
; Converts DISP_HH/MM/SS into segment patterns and writes Seg0-Seg5.
; In Zone 4: loads blinking dashes controlled by TIMER_TOGGLE_DISPL.
; ------------------------------------------------------------------------------
LOAD_SEGMENTS
    ; Zone 4: show blinking dashes.
    BANKSEL     ZONE
    MOVF        ZONE, W
    XORLW       0x04
    BTFSC       STATUS, Z
    GOTO        Blink_Dashes

    ; Load hours tens and units into Seg0, Seg1.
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

    ; Load minutes tens and units into Seg2, Seg3.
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

    ; Load seconds tens and units into Seg4, Seg5.
    BANKSEL     DISP_SS
    MOVF        DISP_SS, W
    CALL        GET_TENS
    CALL        seglookup
    BANKSEL     Seg4
    MOVWF       Seg4

    BANKSEL     DISP_SS
    MOVF        DISP_SS, W
    CALL        GET_UNITS
    CALL        seglookup
    BANKSEL     Seg5
    MOVWF       Seg5
    RETURN

Blink_Dashes
    ; Use TIMER_TOGGLE_DISPL to alternate between dash pattern and blank.
    BANKSEL     TIMER_TOGGLE_DISPL
    BTFSS       TIMER_TOGGLE_DISPL, 0
    GOTO        Dashes_Off

Dashes_on
    ; Load centre-segment (dash) pattern into all six digit buffers.
    MOVLW       b'11111110'         ; Only the middle segment (G) is off
    BANKSEL     Seg0
    MOVWF       Seg0
    BANKSEL     Seg1
    MOVWF       Seg1
    BANKSEL     Seg2
    MOVWF       Seg2
    BANKSEL     Seg3
    MOVWF       Seg3
    BANKSEL     Seg4
    MOVWF       Seg4
    BANKSEL     Seg5
    MOVWF       Seg5
    RETURN

Dashes_Off
    ; All-segments-off pattern to blank the display.
    MOVLW       b'11111111'
    BANKSEL     Seg0
    MOVWF       Seg0
    BANKSEL     Seg1
    MOVWF       Seg1
    BANKSEL     Seg2
    MOVWF       Seg2
    BANKSEL     Seg3
    MOVWF       Seg3
    BANKSEL     Seg4
    MOVWF       Seg4
    BANKSEL     Seg5
    MOVWF       Seg5
    RETURN

; ------------------------------------------------------------------------------
; GET_TENS - extract the tens digit of a value 0-99
; Input  : W = value
; Output : W = tens digit (0-9)
; Algorithm: subtract 10 repeatedly; count subtractions.
; ------------------------------------------------------------------------------
GET_TENS
    BANKSEL     DIV_TEMP
    MOVWF       DIV_TEMP
    BANKSEL     DIV_CNT
    CLRF        DIV_CNT

Get_Tens_Loop
    BANKSEL     DIV_TEMP
    MOVLW       d'10'
    SUBWF       DIV_TEMP, W         ; W = DIV_TEMP - 10
    BTFSS       STATUS, C           ; C=0 means DIV_TEMP < 10 (done)
    GOTO        Get_Tens_Done
    MOVWF       DIV_TEMP            ; Store remainder
    BANKSEL     DIV_CNT
    INCF        DIV_CNT, F
    GOTO        Get_Tens_Loop

Get_Tens_Done
    BANKSEL     DIV_CNT
    MOVF        DIV_CNT, W          ; Return tens digit
    RETURN

; ------------------------------------------------------------------------------
; GET_UNITS - extract the units digit of a value 0-99
; Input  : W = value
; Output : W = units digit (0-9)
; Algorithm: subtract 10 repeatedly; the final remainder is the units digit.
; ------------------------------------------------------------------------------
GET_UNITS
    BANKSEL     DIV_TEMP
    MOVWF       DIV_TEMP

Get_Units_Loop
    MOVLW       d'10'
    SUBWF       DIV_TEMP, W         ; W = DIV_TEMP - 10
    BTFSS       STATUS, C           ; C=0 means DIV_TEMP < 10 (done)
    GOTO        Get_Units_Done
    MOVWF       DIV_TEMP
    GOTO        Get_Units_Loop

Get_Units_Done
    BANKSEL     DIV_TEMP
    MOVF        DIV_TEMP, W         ; Return units digit
    RETURN

; UPDATE_ZONE_TRACKING is defined in eeprom2.inc (guaranteed build path).
; Call it from MAIN_LOOP after CALL DETERMINE_ZONE once per RTC tick.
