; ==============================================================================
; FILE    : eeprom2.inc
; PROJECT : Hydration Monitoring System
; AUTHOR  : Annelisse Silva
;
; DESCRIPTION
; -----------
; EEPROM circular buffer management, compliance tracking, and power-loss
; recovery module.  Built on top of the EEPROM_READ / EEPROM_WRITE primitives
; in eeprom.inc.
;
; EEPROM ADDRESS MAP
; ------------------
; 0x00        : Circular buffer write pointer (1-9)
; 0x01        : Power-loss recovery validity flag (0xAA = valid data)
; 0x02        : Recovery: saved hour_timestamp
; 0x03        : Recovery: saved minute_timestamp
; 0x04        : Recovery: saved second_timestamp
; 0x05        : Recovery: saved ZONE
; 0x06        : Recovery: saved DISP_HH
; 0x07        : Recovery: saved DISP_MM
; 0x08-0x0F   : Compliance record 1  (8 bytes)
; 0x10-0x17   : Compliance record 2
; ... (records 3-9 at 0x18, 0x20, 0x28, 0x30, 0x38, 0x40, 0x48)
; 0x48-0x4F   : Compliance record 9
;
; COMPLIANCE RECORD LAYOUT (8 bytes)
; ------------------------------------
; Byte 0 : hour_timestamp    - RTC hours at drink press
; Byte 1 : minute_timestamp  - RTC minutes at drink press
; Byte 2 : second_timestamp  - RTC seconds at drink press
; Byte 3 : MAX_ZONE_REACHED  - highest zone reached this cycle (1-4)
; Byte 4 : ZONE1_MINS        - minutes spent in Zone 1
; Byte 5 : ZONE2_MINS        - minutes spent in Zone 2
; Byte 6 : ZONE3_MINS        - minutes spent in Zone 3
; Byte 7 : ZONE4_FLAG        - 1 if Zone 4 alarm fired, else 0
;
; CIRCULAR BUFFER OPERATION
; --------------------------
; The write pointer (stored at EEPROM 0x00 and in RAM as EEPROM_PTR) points to
; the next slot to write.  Valid range: 1-9.  When it reaches 10, it wraps to 1,
; overwriting the oldest record. This gives a rolling window of 9 drink events.
;
; Base address = pointer * 8  (three left-shifts; no MUL instruction on PIC16).
;
; POWER-LOSS RECOVERY
; --------------------
; On every drink press, SAVE_RECOVERY_SLOT writes the three timestamp bytes to
; EEPROM 0x02-0x04, THEN writes validity flag 0xAA to 0x01 LAST.
; Writing the flag last means a partial write (power lost mid-write) leaves the
; flag invalid, preventing RESTORE_FROM_EEPROM from loading stale data.
;
; UPDATE_ZONE_TRACKING
; --------------------
; Must be called once per second (inside the INTF block in MAIN_LOOP) after
; DETERMINE_ZONE.  Maintains three compliance fields:
; MAX_ZONE_REACHED : updated whenever ZONE exceeds the stored maximum.
; ZONE4_FLAG       : set to 1 on first second spent in Zone 4.
; ZONEx_MINS       : incremented each time ZONE_SEC_CNT reaches 60 (1 minute).
; ==============================================================================

; --- RAM variables declared here to guarantee single definition site ----------
RECOVERY_OK         EQU     0x5A    ; 1 = valid timestamp restored from EEPROM
ZONE_SEC_CNT        EQU     0x5B    ; Seconds elapsed (0-59) within current zone-minute

; ------------------------------------------------------------------------------
; INIT_EEPROM_SYSTEM
; Reads and validates the circular buffer write pointer on power-up.
; Resets to 1 if the stored value is unwritten (0x00), erased (0xFF), or out
; of range (>= 10).
; Also clears ZONE_SEC_CNT so compliance counting starts fresh.
; ------------------------------------------------------------------------------
INIT_EEPROM_SYSTEM
    ; Read the write pointer from EEPROM address 0x00.
    MOVLW       0x00
    CALL        EEPROM_READ         ; W = stored pointer value
    BANKSEL     EEPROM_PTR
    MOVWF       EEPROM_PTR

    ; Reject 0x00 (unwritten / explicitly zeroed cell).
    MOVF        EEPROM_PTR, W
    BTFSC       STATUS, Z           ; Z=1 means 0x00
    GOTO        Reset_Pointer

    ; Reject 0xFF (erased EEPROM cell on a brand-new device).
    XORLW       0xFF
    BTFSC       STATUS, Z           ; Z=1 means 0xFF
    GOTO        Reset_Pointer

    ; Reject any value >= 10 (valid range is exactly 1-9).
    MOVLW       d'10'
    SUBWF       EEPROM_PTR, W       ; W = EEPROM_PTR - 10
    BTFSC       STATUS, C           ; C=1 means EEPROM_PTR >= 10
    GOTO        Reset_Pointer

    GOTO        EE_Init_Done        ; Pointer is valid

Reset_Pointer
    ; Invalid pointer: reset to 1 and save to EEPROM.
    BANKSEL     EEPROM_PTR
    MOVLW       0x01
    MOVWF       EEPROM_PTR
    BANKSEL     EE_ADDR_L
    CLRF        EE_ADDR_L           ; Target address 0x00
    MOVLW       0x01
    CALL        EEPROM_WRITE        ; Save pointer=1

EE_Init_Done
    ; Clear the per-second accumulator so the first cycle begins at 0.
    BANKSEL     ZONE_SEC_CNT
    CLRF        ZONE_SEC_CNT
    RETURN

; ------------------------------------------------------------------------------
; LOG_HYDRATION_RECORD
; Write an 8-byte compliance record to the current circular buffer slot,
; then advance and wrap the write pointer, then clear per-cycle counters.
; Called from SHORTPRESS in button.inc on every confirmed drink press.
; ------------------------------------------------------------------------------
LOG_HYDRATION_RECORD
    ; --- Step 1: compute base address = EEPROM_PTR * 8 ---
    ; Three left-shifts multiply by 8 (no MUL instruction on PIC16).
    BANKSEL     EEPROM_PTR
    BCF         STATUS, C
    RLF         EEPROM_PTR, W       ; W = PTR * 2
    BANKSEL     EE_ADDR_L
    MOVWF       EE_ADDR_L
    BCF         STATUS, C
    RLF         EE_ADDR_L, F        ; EE_ADDR_L = PTR * 4
    BCF         STATUS, C
    RLF         EE_ADDR_L, F        ; EE_ADDR_L = PTR * 8 = base address

    ; --- Step 2: write 8 bytes sequentially, incrementing address ---
    ; Byte 0: timestamp hours
    BANKSEL     hour_timestamp
    MOVF        hour_timestamp, W
    CALL        EEPROM_WRITE
    BANKSEL     EE_ADDR_L           ; Restore bank (EEPROM_WRITE may change BSR)
    INCF        EE_ADDR_L, F

    ; Byte 1: timestamp minutes
    BANKSEL     minute_timestamp
    MOVF        minute_timestamp, W
    CALL        EEPROM_WRITE
    BANKSEL     EE_ADDR_L
    INCF        EE_ADDR_L, F

    ; Byte 2: timestamp seconds
    BANKSEL     second_timestamp
    MOVF        second_timestamp, W
    CALL        EEPROM_WRITE
    BANKSEL     EE_ADDR_L
    INCF        EE_ADDR_L, F

    ; Byte 3: highest zone reached this cycle
    BANKSEL     MAX_ZONE_REACHED
    MOVF        MAX_ZONE_REACHED, W
    CALL        EEPROM_WRITE
    BANKSEL     EE_ADDR_L
    INCF        EE_ADDR_L, F

    ; Byte 4: minutes spent in Zone 1
    BANKSEL     ZONE1_MINS
    MOVF        ZONE1_MINS, W
    CALL        EEPROM_WRITE
    BANKSEL     EE_ADDR_L
    INCF        EE_ADDR_L, F

    ; Byte 5: minutes spent in Zone 2
    BANKSEL     ZONE2_MINS
    MOVF        ZONE2_MINS, W
    CALL        EEPROM_WRITE
    BANKSEL     EE_ADDR_L
    INCF        EE_ADDR_L, F

    ; Byte 6: minutes spent in Zone 3
    BANKSEL     ZONE3_MINS
    MOVF        ZONE3_MINS, W
    CALL        EEPROM_WRITE
    BANKSEL     EE_ADDR_L
    INCF        EE_ADDR_L, F

    ; Byte 7: Zone 4 alarm flag (no increment after last byte)
    BANKSEL     ZONE4_FLAG
    MOVF        ZONE4_FLAG, W
    CALL        EEPROM_WRITE

    ; --- Step 3: advance pointer; wrap 9 -> 1 ---
    BANKSEL     EEPROM_PTR
    INCF        EEPROM_PTR, F
    MOVLW       d'10'
    SUBWF       EEPROM_PTR, W       ; W = EEPROM_PTR - 10
    BTFSC       STATUS, C           ; C=1 means PTR >= 10 -> wrap
    GOTO        Wrap_Pointer
    GOTO        Save_Pointer

Wrap_Pointer
    ; Buffer full: wrap back to slot 1 (overwrites oldest record).
    BANKSEL     EEPROM_PTR
    MOVLW       0x01
    MOVWF       EEPROM_PTR

Save_Pointer
    ; Persist updated pointer to EEPROM address 0x00.
    BANKSEL     EE_ADDR_L
    CLRF        EE_ADDR_L           ; Target address 0x00
    BANKSEL     EEPROM_PTR
    MOVF        EEPROM_PTR, W
    CALL        EEPROM_WRITE

    ; --- Step 4: clear compliance counters for the next drink cycle ---
    BANKSEL     MAX_ZONE_REACHED
    CLRF        MAX_ZONE_REACHED
    CLRF        ZONE4_FLAG
    BANKSEL     ZONE1_MINS
    CLRF        ZONE1_MINS
    CLRF        ZONE2_MINS
    BANKSEL     ZONE3_MINS
    CLRF        ZONE3_MINS
    BANKSEL     ZONE_SEC_CNT
    CLRF        ZONE_SEC_CNT        ; Reset second counter for next cycle
    RETURN

; ------------------------------------------------------------------------------
; UPDATE_ZONE_TRACKING
; Called once per second (after DETERMINE_ZONE) in the INTF block of MAIN_LOOP.
; Updates MAX_ZONE_REACHED, ZONE4_FLAG, and ZONEx_MINS.
; Uses ZONE_SEC_CNT to accumulate seconds; increments the appropriate
; ZONEx_MINS register when ZONE_SEC_CNT reaches 60 (1 minute).
; ------------------------------------------------------------------------------
UPDATE_ZONE_TRACKING
    ; --- 1. Update MAX_ZONE_REACHED if ZONE is higher ---
    ; SUBWF f,W computes W = f - W.
    ; C=0 (borrow) means f < W, i.e. MAX_ZONE_REACHED < ZONE -> new maximum.
    BANKSEL     ZONE
    MOVF        ZONE, W             ; W = current zone
    BANKSEL     MAX_ZONE_REACHED
    SUBWF       MAX_ZONE_REACHED, W ; W = MAX - ZONE
    BTFSS       STATUS, C           ; C=1 means MAX >= ZONE (no update needed)
    GOTO        UZT_Update_Max
    GOTO        UZT_Check_Zone4

UZT_Update_Max
    BANKSEL     ZONE
    MOVF        ZONE, W
    BANKSEL     MAX_ZONE_REACHED
    MOVWF       MAX_ZONE_REACHED     ; Record new highest zone

UZT_Check_Zone4
    ; --- 2. Handle Zone 4 separately: set flag, skip minute counting ---
    BANKSEL     ZONE
    MOVF        ZONE, W
    XORLW       0x04                ; Z=1 if ZONE == 4
    BTFSS       STATUS, Z           ; Skip if ZONE == 4
    GOTO        UZT_Sec_Count       ; Not Zone 4: count seconds normally

    ; Zone 4: set flag and exit without counting minutes.
    BANKSEL     ZONE4_FLAG
    MOVLW       0x01
    MOVWF       ZONE4_FLAG
    GOTO        UZT_Done

UZT_Sec_Count
    ; --- 3. Count seconds; increment ZONEx_MINS at each full minute ---
    BANKSEL     ZONE_SEC_CNT
    INCF        ZONE_SEC_CNT, F     ; One more second in this zone
    MOVLW       d'60'
    SUBWF       ZONE_SEC_CNT, W     ; W = ZONE_SEC_CNT - 60
    BTFSS       STATUS, C           ; C=1 means >= 60 seconds
    GOTO        UZT_Done            ; Not yet a full minute

    ; 60 seconds elapsed: reset and log one minute to the current zone.
    BANKSEL     ZONE_SEC_CNT
    CLRF        ZONE_SEC_CNT

    BANKSEL     ZONE
    MOVF        ZONE, W
    XORLW       0x01                ; Zone 1?
    BTFSS       STATUS, Z
    GOTO        UZT_Not_Z1
    BANKSEL     ZONE1_MINS
    INCF        ZONE1_MINS, F
    GOTO        UZT_Done

UZT_Not_Z1
    BANKSEL     ZONE
    MOVF        ZONE, W
    XORLW       0x02                ; Zone 2?
    BTFSS       STATUS, Z
    GOTO        UZT_Inc_Z3
    BANKSEL     ZONE2_MINS
    INCF        ZONE2_MINS, F
    GOTO        UZT_Done

UZT_Inc_Z3
    BANKSEL     ZONE3_MINS          ; Must be Zone 3
    INCF        ZONE3_MINS, F

UZT_Done
    RETURN

; ------------------------------------------------------------------------------
; SAVE_RECOVERY_SLOT
; Persists the last drink timestamp to EEPROM addresses 0x01-0x04.
; The validity flag (0xAA) is written LAST so that a power loss during writing
; leaves the flag invalid and prevents corrupt data from being restored.
; ------------------------------------------------------------------------------
SAVE_RECOVERY_SLOT
    ; Write hour_timestamp to address 0x02.
    BANKSEL     EE_ADDR_L
    MOVLW       0x02
    MOVWF       EE_ADDR_L
    BANKSEL     hour_timestamp
    MOVF        hour_timestamp, W
    CALL        EEPROM_WRITE

    ; Write minute_timestamp to address 0x03.
    BANKSEL     EE_ADDR_L
    MOVLW       0x03
    MOVWF       EE_ADDR_L
    BANKSEL     minute_timestamp
    MOVF        minute_timestamp, W
    CALL        EEPROM_WRITE

    ; Write second_timestamp to address 0x04.
    BANKSEL     EE_ADDR_L
    MOVLW       0x04
    MOVWF       EE_ADDR_L
    BANKSEL     second_timestamp
    MOVF        second_timestamp, W
    CALL        EEPROM_WRITE

    ; Write validity flag 0xAA to address 0x01 LAST.
    ; Only reached if all three timestamp writes completed successfully.
    BANKSEL     EE_ADDR_L
    MOVLW       0x01
    MOVWF       EE_ADDR_L
    MOVLW       0xAA
    CALL        EEPROM_WRITE
    RETURN

; ------------------------------------------------------------------------------
; SAVE_DISPLAY_STATE
; Called once per second from the INTF block in MAIN_LOOP.
; Writes the current ZONE, DISP_HH, and DISP_MM to EEPROM addresses 0x05-0x07
; so that on the next power-up RESTORE_FROM_EEPROM can reload them and 
; LOAD_SEGMENTS can show the last visible countdown immediately.
; ------------------------------------------------------------------------------
SAVE_DISPLAY_STATE
    ; --- Write ZONE to address 0x05 ---
    BANKSEL     EE_ADDR_L
    MOVLW       0x05
    MOVWF       EE_ADDR_L
    BANKSEL     ZONE
    MOVF        ZONE, W
    CALL        EEPROM_WRITE

    ; --- Write DISP_HH to address 0x06 ---
    BANKSEL     EE_ADDR_L
    MOVLW       0x06
    MOVWF       EE_ADDR_L
    BANKSEL     DISP_HH
    MOVF        DISP_HH, W
    CALL        EEPROM_WRITE

    ; --- Write DISP_MM to address 0x07 ---
    BANKSEL     EE_ADDR_L
    MOVLW       0x07
    MOVWF       EE_ADDR_L
    BANKSEL     DISP_MM
    MOVF        DISP_MM, W
    CALL        EEPROM_WRITE
    RETURN

; ------------------------------------------------------------------------------
; RESTORE_FROM_EEPROM
; Called once on power-up after INIT_EEPROM_SYSTEM.
; Reads validity flag at 0x01; if 0xAA, restores timestamp, saved display state, 
; and rebuilds T_L.
; Output: RECOVERY_OK = 1 (restored) or 0 (no valid data - fresh start needed)
; ------------------------------------------------------------------------------
RESTORE_FROM_EEPROM
    ; Check validity flag at address 0x01.
    MOVLW       0x01
    CALL        EEPROM_READ         ; W = stored flag byte
    XORLW       0xAA                ; W = 0 only if byte was 0xAA
    BTFSS       STATUS, Z           ; Z=1 means flag is valid
    GOTO        EE_Recovery_Invalid

    ; Valid flag: restore timestamp from addresses 0x02-0x04.
    MOVLW       0x02
    CALL        EEPROM_READ
    BANKSEL     hour_timestamp
    MOVWF       hour_timestamp      ; Restore saved hours

    MOVLW       0x03
    CALL        EEPROM_READ
    BANKSEL     minute_timestamp
    MOVWF       minute_timestamp    ; Restore saved minutes

    MOVLW       0x04
    CALL        EEPROM_READ
    BANKSEL     second_timestamp
    MOVWF       second_timestamp    ; Restore saved seconds

    ; --- Read last ZONE from address 0x05 ---
    MOVLW       0x05
    CALL        EEPROM_READ
    BANKSEL     ZONE
    MOVWF       ZONE

    ; --- Read last DISP_HH from address 0x06 ---
    MOVLW       0x06
    CALL        EEPROM_READ
    BANKSEL     DISP_HH
    MOVWF       DISP_HH

    ; --- Read last DISP_MM from address 0x07 ---
    MOVLW       0x07
    CALL        EEPROM_READ
    BANKSEL     DISP_MM
    MOVWF       DISP_MM

    ; Rebuild T_L = (hour_timestamp * 60) + minute_timestamp.
    ; This lets GET_ELAPSED_TIME compute the correct elapsed time.
    CALL        UPDATE_T_L

    ; Signal that a valid recovery occurred.
    BANKSEL     RECOVERY_OK
    MOVLW       0x01
    MOVWF       RECOVERY_OK         ; RECOVERY_OK = 1
    RETURN

EE_Recovery_Invalid
    ; No valid recovery data: signal fresh start.
    BANKSEL     RECOVERY_OK
    CLRF        RECOVERY_OK         ; RECOVERY_OK = 0
    RETURN