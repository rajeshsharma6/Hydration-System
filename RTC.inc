; ==============================================================================
; FILE    : RTC.inc
; PROJECT : Hydration Monitoring System
; AUTHOR  : Jonathan Ramsundar
;
; DESCRIPTION
; -----------
; DS1307 Real-Time Clock I2C driver and time arithmetic module.
; Provides all communication with the external DS1307 RTC chip, BCD-to-decimal
; conversion, and the 16-bit arithmetic needed to work in total-minutes units.
;
; I2C CHANNEL : SSP2 (hardware I2C peripheral 2)
; I2C PINS    : RB1 = SCL (clock), RB2 = SDA (data) - routed via PPS in config.inc
; DS1307 ADDRESS : 0xD0 (write), 0xD1 (read)   (7-bit address 0x68, shifted left)
;
; BAUD RATE CALCULATION (4 MHz oscillator, target 100 kHz)
;   FOSC / (4 * (SSP2ADD + 1)) = baud rate
;   4,000,000 / (4 * 10) = 100,000 Hz  =>  SSP2ADD = 9 = b'00001001'
;
; HOW AN I2C READ TRANSACTION WORKS
; -----------------------------------
; The DS1307 uses a combined write-then-read sequence:
;   START -> [0xD0 W/ACK] -> [reg_addr/ACK] -> RESTART -> [0xD1 R/ACK]
;         -> [data/ACK] -> [data/ACK] -> [data/NACK] -> STOP
;
; Write phase: DS1307 is addressed for write (0xD0); register pointer 0x00
;              (seconds) is sent.
; Restart: a REPEATED START re-asserts bus ownership without a STOP.
; Read phase: DS1307 is addressed for read (0xD1); it auto-increments through
;             registers: seconds (0x00), minutes (0x01), hours (0x02).
; ACK on each byte except the last (NACK on hours tells the DS1307 to stop).
;
; BCD FORMAT
; ----------
; The DS1307 stores time in Packed BCD.  For example:
;   52 minutes is stored as 0x52 (upper nibble = 5, lower nibble = 2).
; CONVERT_BCD decodes this to the integer 52 using shift-and-add multiply:
;   decimal = (upper_nibble * 10) + lower_nibble = (5 * 10) + 2 = 52
;   10x = 2x + 8x  (uses RLF shifts; no MUL instruction on PIC16)
;
; SPECIAL MASK VALUES
;   seconds register : bit 7 = Clock Halt (CH) bit - mask with 0x7F to clear it
;   hours   register : bit 6 = 12/24-hour mode, bit 5 = AM/PM - mask with 0x3F
;
; TIME ARITHMETIC - TOTAL MINUTES
; ---------------------------------
; All elapsed-time calculations use "total minutes since midnight":
;   total_minutes = (hours * 60) + minutes
; This converts 2D time (HH:MM) into a single 16-bit number that can be
; subtracted directly.  CONVERT_HOURS_TO_MINS uses shift-and-add:
;   60x = 4x + 8x + 16x + 32x  (four left-shifts accumulated into RES_LO/RES_HI)
;
; MIDNIGHT ROLLOVER
; -----------------
; If the user drank at 23:50 and the current time is 00:15:
;   T_L = 1430 minutes, T_NOW = 15 minutes -> naive subtraction is negative.
; GET_ELAPSED_TIME detects T_NOW < T_L and uses:
;   ELAPSED = (1440 - T_L) + T_NOW  (1440 = minutes in a day = 0x05A0)
; ==============================================================================

; ------------------------------------------------------------------------------
; CONFIGURE_SQW
; Enables the DS1307's 1 Hz square-wave output on the SQW/OUT pin.
; This signal connects to the external INT input; each falling edge sets PIR0,INTF.
; Control register 0x07: SQWE=1 (bit 4), RS1=0, RS0=0 -> 1 Hz rate.
; ------------------------------------------------------------------------------
CONFIGURE_SQW
    CALL        I2C2_Start

    MOVLW       0xD0                ; DS1307 write address
    CALL        writing_to_RTC
    BTFSC       STATUS, C           ; C=1 = NACK = no device - abort
    GOTO        SQW_Done

    MOVLW       0x07                ; Point to control register
    CALL        writing_to_RTC
    BTFSC       STATUS, C
    GOTO        SQW_Done

    MOVLW       0x10                ; SQWE=1, RS1=0, RS0=0 -> 1 Hz output
    CALL        writing_to_RTC

SQW_Done
    CALL        I2C2_Stop
    RETURN

; ------------------------------------------------------------------------------
; configure_RTC
; Initialises SSP2 as an I2C master at 100 kHz.
; Must be called before any DS1307 communication.
; SSP2CON1: SSPEN=1 (enable SSP), SSPM=1000 (I2C master mode).
; ------------------------------------------------------------------------------
configure_RTC
    ; Set I2C baud rate: SSP2ADD = 9 for 100 kHz at 4 MHz FOSC.
    BANKSEL     SSP2ADD
    MOVLW       b'00001001'         ; SSP2ADD = 9 -> 100 kHz
    MOVWF       SSP2ADD

    ; Enable SSP2 in I2C master mode.
    ; b'00101000': bit 5=SSPEN (enable), bits 3-0=1000 (I2C master)
    BANKSEL     SSP2CON1
    MOVLW       b'00101000'
    MOVWF       SSP2CON1
    RETURN

; ------------------------------------------------------------------------------
; writing_the_date
; Writes the initial date and time to DS1307 registers 0x00-0x06.
; The values are hard-coded at assembly time; update before each deployment.
; Registers are written sequentially starting at address 0x00.
; ------------------------------------------------------------------------------
writing_the_date
    CALL        I2C2_Start

    MOVLW       0xD0                ; DS1307 write address
    CALL        writing_to_RTC
    BTFSC       STATUS, C
    GOTO        RTC_Finish

    MOVLW       0x00                ; Start at register 0x00 (seconds)
    CALL        writing_to_RTC
    BTFSC       STATUS, C
    GOTO        RTC_Finish

    MOVLW       0x00                ; Seconds = 0x00 (00 BCD)
    CALL        writing_to_RTC
    BTFSC       STATUS, C
    GOTO        RTC_Finish

    MOVLW       0x52                ; Minutes = 0x52 (52 BCD)
    CALL        writing_to_RTC
    BTFSC       STATUS, C
    GOTO        RTC_Finish

    MOVLW       0x20                ; Hours = 0x20 (20 BCD, 24-hr mode)
    CALL        writing_to_RTC
    BTFSC       STATUS, C
    GOTO        RTC_Finish

    MOVLW       0x01                ; Day of week = 0x01 (Sunday)
    CALL        writing_to_RTC
    BTFSC       STATUS, C
    GOTO        RTC_Finish

    MOVLW       0x29                ; Date = 0x29 (29th BCD)
    CALL        writing_to_RTC
    BTFSC       STATUS, C
    GOTO        RTC_Finish

    MOVLW       0x03                ; Month = 0x03 (March BCD)
    CALL        writing_to_RTC
    BTFSC       STATUS, C
    GOTO        RTC_Finish

    MOVLW       0x26                ; Year = 0x26 (2026 BCD)
    CALL        writing_to_RTC
    BTFSC       STATUS, C
    GOTO        RTC_Finish

RTC_Finish
    CALL        I2C2_Stop
    RETURN

; ------------------------------------------------------------------------------
; I2C2_Start - generate an I2C START condition on the SSP2 bus
; Clears SSP2IF, asserts SEN, polls until hardware clears the flag.
; ------------------------------------------------------------------------------
I2C2_Start
    BANKSEL     PIR3
    BCF         PIR3, SSP2IF        ; Clear interrupt flag before use

    BANKSEL     SSP2CON2
    BSF         SSP2CON2, SEN       ; Assert START condition

wait_start
    BANKSEL     PIR3
    BTFSS       PIR3, SSP2IF        ; Poll until START is complete
    GOTO        wait_start
    BCF         PIR3, SSP2IF        ; Clear flag
    RETURN

; ------------------------------------------------------------------------------
; writing_to_RTC - transmit one byte over I2C and check acknowledgement
; Input  : W = byte to transmit
; Output : STATUS,C = 0 on ACK (success), 1 on NACK (failure / no device)
; ------------------------------------------------------------------------------
writing_to_RTC
    ; Writing to SSP2BUF starts the hardware transmission automatically.
    BANKSEL     SSP2BUF
    MOVWF       SSP2BUF             ; Load byte into transmit buffer

    ; Wait for the 9-bit frame (8 data + 1 ACK/NACK) to complete.
Write_Wait
    BANKSEL     PIR3
    BTFSS       PIR3, SSP2IF        ; Poll SSP2IF
    GOTO        Write_Wait
    BCF         PIR3, SSP2IF        ; Clear flag

    ; Check ACKSTAT: 0 = slave acknowledged, 1 = slave did not acknowledge.
    BANKSEL     SSP2CON2
    BTFSC       SSP2CON2, ACKSTAT   ; Skip if ACKSTAT=0 (ACK received)
    GOTO        Write_NACK

Write_ACK
    BCF         STATUS, C           ; C=0 signals success
    RETURN

Write_NACK
    BSF         STATUS, C           ; C=1 signals NACK failure
    RETURN

; ------------------------------------------------------------------------------
; I2C2_Stop - generate an I2C STOP condition on the SSP2 bus
; ------------------------------------------------------------------------------
I2C2_Stop
    BANKSEL     PIR3
    BCF         PIR3, SSP2IF

    BANKSEL     SSP2CON2
    BSF         SSP2CON2, PEN       ; Assert STOP condition

Stop_Wait
    BANKSEL     PIR3
    BTFSS       PIR3, SSP2IF
    GOTO        Stop_Wait
    BCF         PIR3, SSP2IF
    RETURN

; ------------------------------------------------------------------------------
; RTC_Read_Time
; Reads seconds, minutes, and hours from DS1307.
; Converts each from BCD to decimal and stores in decimal_seconds/minutes/hours.
; ------------------------------------------------------------------------------
RTC_Read_Time
    CALL        I2C2_Start

    MOVLW       0xD0                ; Write address: set register pointer
    CALL        writing_to_RTC
    BTFSC       STATUS, C
    GOTO        RTC_Stop

    MOVLW       0x00                ; Set register pointer to 0x00 (seconds)
    CALL        writing_to_RTC
    BTFSC       STATUS, C
    GOTO        RTC_Stop

    CALL        I2C2_Restart        ; Repeated START to switch to read mode

    MOVLW       0xD1                ; Read address
    CALL        writing_to_RTC
    BTFSC       STATUS, C
    GOTO        RTC_Stop

    ; Read seconds register.  Mask bit 7 (CH oscillator halt bit).
    CALL        I2C2_ReadByte_ACK
    ANDLW       0x7F                ; Clear CH bit to get pure BCD seconds
    BANKSEL     seconds
    MOVWF       seconds
    CALL        CONVERT_BCD         ; BCD -> decimal in W
    BANKSEL     decimal_seconds
    MOVWF       decimal_seconds

    ; Read minutes register.  Mask bit 7 (unused in this register).
    CALL        I2C2_ReadByte_ACK
    ANDLW       0x7F
    BANKSEL     minutes
    MOVWF       minutes
    CALL        CONVERT_BCD
    BANKSEL     decimal_minutes
    MOVWF       decimal_minutes

    ; Read hours register (last byte: send NACK to end transaction).
    ; Mask bits 7-6 (12/24-hr mode and AM/PM flags) to get pure BCD hours.
    CALL        I2C2_ReadByte_NACK
    ANDLW       0x3F                ; Clear mode bits
    BANKSEL     hours
    MOVWF       hours
    ANDLW       b'00111111'         ; Redundant mask for safety
    CALL        CONVERT_BCD
    BANKSEL     decimal_hours
    MOVWF       decimal_hours

RTC_Stop
    CALL        I2C2_Stop
    RETURN

; ------------------------------------------------------------------------------
; I2C2_ReadByte_ACK - read one byte and send ACK (more bytes will follow)
; Output : W = received byte
; ------------------------------------------------------------------------------
I2C2_ReadByte_ACK
    BANKSEL     SSP2CON2
    BSF         SSP2CON2, RCEN      ; Enable receive mode

Wait_Receive
    BANKSEL     PIR3
    BTFSS       PIR3, SSP2IF
    GOTO        Wait_Receive
    BCF         PIR3, SSP2IF

    BANKSEL     SSP2BUF
    MOVF        SSP2BUF, W          ; Read received byte

    ; Send ACK: ACKDT=0 means ACK; assert ACKEN to send it.
    BANKSEL     SSP2CON2
    BCF         SSP2CON2, ACKDT     ; 0 = ACK
    BSF         SSP2CON2, ACKEN     ; Initiate acknowledge

Wait_ACK
    BANKSEL     PIR3
    BTFSS       PIR3, SSP2IF
    GOTO        Wait_ACK
    BCF         PIR3, SSP2IF
    RETURN

; ------------------------------------------------------------------------------
; I2C2_Restart - generate an I2C Repeated START condition
; Used between the write and read phases of a combined transaction.
; ------------------------------------------------------------------------------
I2C2_Restart
    BANKSEL     SSP2CON2
    BSF         SSP2CON2, RSEN      ; Assert repeated START

Wait_RSEN
    BANKSEL     PIR3
    BTFSS       PIR3, SSP2IF
    GOTO        Wait_RSEN
    BCF         PIR3, SSP2IF
    RETURN

; ------------------------------------------------------------------------------
; I2C2_ReadByte_NACK - read one byte and send NACK (last byte in transaction)
; Output : W = received byte
; ------------------------------------------------------------------------------
I2C2_ReadByte_NACK
    BANKSEL     SSP2CON2
    BSF         SSP2CON2, RCEN      ; Enable receive mode

Wait_Receive2
    BANKSEL     PIR3
    BTFSS       PIR3, SSP2IF
    GOTO        Wait_Receive2
    BCF         PIR3, SSP2IF

    BANKSEL     SSP2BUF
    MOVF        SSP2BUF, W          ; Read received byte

    ; Send NACK: ACKDT=1 tells the slave this is the last byte.
    BANKSEL     SSP2CON2
    BSF         SSP2CON2, ACKDT     ; 1 = NACK
    BSF         SSP2CON2, ACKEN

Wait_NACK
    BANKSEL     PIR3
    BTFSS       PIR3, SSP2IF
    GOTO        Wait_NACK
    BCF         PIR3, SSP2IF
    RETURN

; ------------------------------------------------------------------------------
; CONVERT_BCD
; Convert a packed BCD byte to a decimal integer.
; Input  : W = BCD byte (e.g. 0x52 = 52 decimal)
; Output : W = decimal value (e.g. 52)
; Method : decimal = (upper_nibble * 10) + lower_nibble
;          10x = 2x + 8x  (shift-and-add; no MUL instruction on PIC16)
; ------------------------------------------------------------------------------
CONVERT_BCD
    BANKSEL     temp_bcd
    MOVWF       temp_bcd            ; Save full BCD byte

    ; Extract lower nibble (BCD units digit).
    ANDLW       b'00001111'
    BANKSEL     lower_nibble
    MOVWF       lower_nibble

    ; Extract upper nibble (BCD tens digit) by swapping nibbles first.
    BANKSEL     temp_bcd
    SWAPF       temp_bcd, W         ; Bring upper nibble to lower position
    ANDLW       b'00001111'         ; Mask to keep only the swapped nibble
    BANKSEL     upper_nibble
    MOVWF       upper_nibble

    ; Compute upper_nibble * 10 using 2x + 8x:
    ; results_upper = upper_nibble (x); shift left to get 2x.
    BANKSEL     results_upper
    MOVWF       results_upper
    BCF         STATUS, C
    RLF         results_upper, F    ; results_upper = 2x

    ; Shift upper_nibble three times to get 8x.
    BANKSEL     upper_nibble
    BCF         STATUS, C
    RLF         upper_nibble, F     ; 2x
    BCF         STATUS, C
    RLF         upper_nibble, F     ; 4x
    BCF         STATUS, C
    RLF         upper_nibble, W     ; W = 8x

    ; W = 8x + 2x = 10x  then add lower_nibble for final result.
    BANKSEL     results_upper
    ADDWF       results_upper, W    ; W = 10x
    BANKSEL     lower_nibble
    ADDWF       lower_nibble, W     ; W = 10x + lower_nibble = decimal value
    RETURN

; ------------------------------------------------------------------------------
; CONVERT_HOURS_TO_MINS
; Multiply hours (0-23) by 60 to get total minutes.  Result in RES_LO/RES_HI.
; Input  : W = hours
; Output : RES_LO / RES_HI = hours * 60  (16-bit)
; Method : 60x = 4x + 8x + 16x + 32x  (shift-and-add accumulation)
; ------------------------------------------------------------------------------
CONVERT_HOURS_TO_MINS
    ; Initialise 16-bit result and working registers.
    CLRF        RES_LO
    CLRF        RES_HI
    BANKSEL     TEMP_LO
    MOVWF       TEMP_LO             ; TEMP_LO = hours
    BANKSEL     TEMP_HI
    CLRF        TEMP_HI             ; TEMP_HI = 0 (16-bit zero-extend)

    ; TEMP = hours * 4 (two left-shifts)
    BANKSEL     TEMP_LO
    LSLF        TEMP_LO, F          ; * 2
    BANKSEL     TEMP_HI
    RLF         TEMP_HI, F          ; Carry into high byte
    BANKSEL     TEMP_LO
    LSLF        TEMP_LO, F          ; * 4
    BANKSEL     TEMP_HI
    RLF         TEMP_HI, F

    ; Accumulate 4x into RES.
    BANKSEL     TEMP_LO
    MOVF        TEMP_LO, W
    BANKSEL     RES_LO
    MOVWF       RES_LO
    BANKSEL     TEMP_HI
    MOVF        TEMP_HI, W
    BANKSEL     RES_HI
    MOVWF       RES_HI              ; RES = 4x

    ; TEMP = 4x * 2 = 8x
    BANKSEL     TEMP_LO
    LSLF        TEMP_LO, F
    BANKSEL     TEMP_HI
    RLF         TEMP_HI, F

    ; Accumulate 8x: RES = 4x + 8x = 12x
    BANKSEL     TEMP_LO
    MOVF        TEMP_LO, W
    BANKSEL     RES_LO
    ADDWF       RES_LO, F
    BANKSEL     TEMP_HI
    MOVF        TEMP_HI, W
    BANKSEL     RES_HI
    ADDWFC      RES_HI, F           ; ADDWFC includes carry from low byte

    ; TEMP = 8x * 2 = 16x; accumulate: RES = 12x + 16x = 28x
    BANKSEL     TEMP_LO
    LSLF        TEMP_LO, F
    BANKSEL     TEMP_HI
    RLF         TEMP_HI, F
    BANKSEL     TEMP_LO
    MOVF        TEMP_LO, W
    BANKSEL     RES_LO
    ADDWF       RES_LO, F
    BANKSEL     TEMP_HI
    MOVF        TEMP_HI, W
    BANKSEL     RES_HI
    ADDWFC      RES_HI, F           ; RES = 28x

    ; TEMP = 16x * 2 = 32x; accumulate: RES = 28x + 32x = 60x
    BANKSEL     TEMP_LO
    LSLF        TEMP_LO, F
    BANKSEL     TEMP_HI
    RLF         TEMP_HI, F
    BANKSEL     TEMP_LO
    MOVF        TEMP_LO, W
    BANKSEL     RES_LO
    ADDWF       RES_LO, F
    BANKSEL     TEMP_HI
    MOVF        TEMP_HI, W
    BANKSEL     RES_HI
    ADDWFC      RES_HI, F           ; RES = 60x = hours * 60
    RETURN

; ------------------------------------------------------------------------------
; UPDATE_T_NOW
; Converts current decoded time to total minutes since midnight in T_NOW.
; Input  : decimal_hours, decimal_minutes
; Output : T_NOW_LO / T_NOW_HI  = (decimal_hours * 60) + decimal_minutes
; ------------------------------------------------------------------------------
UPDATE_T_NOW
    BANKSEL     decimal_hours
    MOVF        decimal_hours, W    ; Load current hours
    CALL        CONVERT_HOURS_TO_MINS ; -> RES_LO/RES_HI

    MOVF        decimal_minutes, W  ; Add current minutes
    ADDWF       RES_LO, F
    MOVLW       d'0'
    ADDWFC      RES_HI, F           ; Carry from minutes addition

    MOVF        RES_LO, W
    MOVWF       T_NOW_LO            ; Save to T_NOW
    MOVF        RES_HI, W
    MOVWF       T_NOW_HI
    RETURN

; ------------------------------------------------------------------------------
; UPDATE_T_L
; Converts the stored timestamp to total minutes since midnight in T_L.
; Input  : hour_timestamp, minute_timestamp
; Output : T_L_LO / T_L_HI = (hour_timestamp * 60) + minute_timestamp
; ------------------------------------------------------------------------------
UPDATE_T_L
    MOVF        hour_timestamp, W   ; Load timestamp hours
    CALL        CONVERT_HOURS_TO_MINS

    MOVF        minute_timestamp, W ; Add timestamp minutes
    ADDWF       RES_LO, F
    MOVLW       d'0'
    ADDWFC      RES_HI, F

    MOVF        RES_LO, W
    MOVWF       T_L_LO
    MOVF        RES_HI, W
    MOVWF       T_L_HI
    RETURN

; ------------------------------------------------------------------------------
; GET_ELAPSED_TIME
; Computes ELAPSED = T_NOW - T_L with midnight rollover correction.
; If T_NOW < T_L (midnight has passed), uses: ELAPSED = (1440 - T_L) + T_NOW
; Input  : T_NOW_LO/HI, T_L_LO/HI
; Output : ELAPSED_LO / ELAPSED_HI
; ------------------------------------------------------------------------------
GET_ELAPSED_TIME
    ; Check whether T_NOW < T_L (midnight rollover has occurred).
    BANKSEL     T_NOW_HI
    MOVF        T_L_HI, W
    SUBWF       T_NOW_HI, W         ; W = T_NOW_HI - T_L_HI
    BTFSS       STATUS, C           ; C=0 = borrow = T_NOW < T_L
    GOTO        Midnight_Rollover

    BTFSS       STATUS, Z           ; If HI bytes not equal, no rollover
    GOTO        No_Rollover

    ; HI bytes equal: check low bytes.
    BANKSEL     T_NOW_LO
    MOVF        T_L_LO, W
    SUBWF       T_NOW_LO, W         ; W = T_NOW_LO - T_L_LO
    BTFSS       STATUS, C           ; C=0 = T_NOW_LO < T_L_LO -> rollover
    GOTO        Midnight_Rollover

No_Rollover
    ; Simple case: ELAPSED = T_NOW - T_L (both 16-bit)
    BANKSEL     T_L_LO
    MOVF        T_L_LO, W
    BANKSEL     T_NOW_LO
    SUBWF       T_NOW_LO, W         ; W = T_NOW_LO - T_L_LO
    BANKSEL     ELAPSED_LO
    MOVWF       ELAPSED_LO

    BANKSEL     T_L_HI
    MOVF        T_L_HI, W
    BANKSEL     T_NOW_HI
    SUBWFB      T_NOW_HI, W         ; W = T_NOW_HI - T_L_HI - borrow
    BANKSEL     ELAPSED_HI
    MOVWF       ELAPSED_HI
    RETURN

Midnight_Rollover
    ; ELAPSED = (1440 - T_L) + T_NOW
    ; 1440 minutes = 0x05A0
    MOVLW       0xA0
    BANKSEL     TEMP_LO
    MOVWF       TEMP_LO             ; Low byte of 1440
    MOVLW       0x05
    BANKSEL     TEMP_HI
    MOVWF       TEMP_HI             ; High byte of 1440

    ; Step 1: ELAPSED = 1440 - T_L  (16-bit subtraction)
    BANKSEL     T_L_LO
    MOVF        T_L_LO, W
    BANKSEL     TEMP_LO
    SUBWF       TEMP_LO, W          ; W = 1440_LO - T_L_LO
    BANKSEL     ELAPSED_LO
    MOVWF       ELAPSED_LO

    BANKSEL     T_L_HI
    MOVF        T_L_HI, W
    BANKSEL     TEMP_HI
    SUBWFB      TEMP_HI, W          ; W = 1440_HI - T_L_HI - borrow
    BANKSEL     ELAPSED_HI
    MOVWF       ELAPSED_HI

    ; Step 2: ELAPSED += T_NOW
    BANKSEL     T_NOW_LO
    MOVF        T_NOW_LO, W
    BANKSEL     ELAPSED_LO
    ADDWF       ELAPSED_LO, F

    BANKSEL     T_NOW_HI
    MOVF        T_NOW_HI, W
    BANKSEL     ELAPSED_HI
    ADDWFC      ELAPSED_HI, F       ; Add with carry from low byte
    RETURN
