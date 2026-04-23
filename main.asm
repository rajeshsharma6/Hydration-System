; ==============================================================================
; FILE    : main.asm
; PROJECT : Hydration Monitoring System
; TARGET  : PIC16F18877
; AUTHOR  : GROUP M2 - Annelisse Silva, Jonathan Ramsundar, Rajesh Sharma , Caroline Fortune, Aaron Howard
;
; SYSTEM BEHAVIOUR OVERVIEW
; -------------------------
; After the user presses the hydration button (RE0), the device tracks elapsed
; time from that press.  As time grows, escalating zone alarms fire:
;   Zone 1 (0-60 min)   : Silent.         LED off.
;   Zone 2 (60-180 min) : 500 Hz beep 1 s every 15 min. LED blinks 1 s.
;   Zone 3 (180-240 min): 1000 Hz beep 1 s every 5 min. LED blinks 0.5 s.
;   Zone 4 (240+ min)   : 2000 Hz continuous. LED steady on.
; On every press, an 8-byte compliance record is logged to EEPROM.
; On power-up, the last timestamp is restored so the countdown resumes
; correctly after a power loss.
;
; OSCILLATOR : 4 MHz external crystal (HS mode)
; ==============================================================================

                LIST        p=PIC16F18877
                #INCLUDE    <p16f18877.inc>

; ==============================================================================
; CONFIGURATION 

                __CONFIG    _CONFIG1, _FEXTOSC_HS & _RSTOSC_EXT1X & _CLKOUTEN_OFF & _CSWEN_OFF & _FCMEN_OFF
                __CONFIG    _CONFIG2, _MCLRE_ON & _PWRTE_OFF & _LPBOREN_OFF & _BOREN_OFF & _BORV_LO & _ZCD_OFF & _PPS1WAY_OFF & _STVREN_ON
                __CONFIG    _CONFIG3, _WDTCPS_WDTCPS_31 & _WDTE_OFF & _WDTCWS_WDTCWS_7 & _WDTCCS_SC
                __CONFIG    _CONFIG4, _WRT_OFF & _SCANE_not_available & _LVP_ON
                __CONFIG    _CONFIG5, _CP_OFF & _CPD_OFF

; --- RTC raw and decoded time registers (Bank 0, 0x20-0x29) ------------------
seconds             EQU     0x20    ; Raw BCD seconds register from DS1307
minutes             EQU     0x21    ; Raw BCD minutes register from DS1307
hours               EQU     0x22    ; Raw BCD hours register from DS1307
temp_bcd            EQU     0x23    ; Scratch byte used by CONVERT_BCD
lower_nibble        EQU     0x24    ; BCD units nibble extracted in CONVERT_BCD
upper_nibble        EQU     0x25    ; BCD tens nibble extracted in CONVERT_BCD
results_upper       EQU     0x26    ; Intermediate value during BCD x10 multiply
decimal_seconds     EQU     0x27    ; Converted decimal seconds  (0-59)
decimal_minutes     EQU     0x28    ; Converted decimal minutes  (0-59)
decimal_hours       EQU     0x29    ; Converted decimal hours    (0-23)

; --- 16-bit arithmetic scratch registers (Bank 0, 0x30-0x35) -----------------
TEMP_LO             EQU     0x30    ; Low  byte of a temporary 16-bit value
TEMP_HI             EQU     0x31    ; High byte of a temporary 16-bit value
RES_LO              EQU     0x32    ; Low  byte of a 16-bit arithmetic result
RES_HI              EQU     0x33    ; High byte of a 16-bit arithmetic result
T_NOW_LO            EQU     0x34    ; Current time as total minutes - low byte
T_NOW_HI            EQU     0x35    ; Current time as total minutes - high byte

; --- Hydration event timestamp registers (Bank 0, 0x36-0x3A) -----------------
hour_timestamp      EQU     0x36    ; Hour   captured at last button press
minute_timestamp    EQU     0x37    ; Minute captured at last button press
T_L_LO              EQU     0x38    ; Last-press time in total minutes - low byte
T_L_HI              EQU     0x39    ; Last-press time in total minutes - high byte
second_timestamp    EQU     0x3A    ; Second captured at last button press

; --- Elapsed time result (Bank 0, 0x40-0x41) ---------------------------------
ELAPSED_LO          EQU     0x40    ; Minutes elapsed since last press - low byte
ELAPSED_HI          EQU     0x41    ; Minutes elapsed since last press - high byte

; --- Zone and display working registers (Bank 0, 0x42-0x4F) ------------------
ZONE                EQU     0x42    ; Current hydration zone (1-4)
REMAINING           EQU     0x43    ; Minutes remaining until next zone boundary
DISP_HH             EQU     0x44    ; Hours  component for 7-seg display
DISP_MM             EQU     0x45    ; Minutes component for 7-seg display
DISP_SS             EQU     0x46    ; Seconds component for 7-seg display
DIV_TEMP            EQU     0x47    ; Division loop working register (shared)
DIV_CNT             EQU     0x48    ; Division loop count register (shared)

; --- EEPROM management (Bank 0, 0x4A-0x4F) -----------------------------------
EEPROM_PTR          EQU     0x4A    ; Circular buffer write pointer (1-9)
EE_ADDR_L           EQU     0x4B    ; EEPROM target address for current write
EE_DATA_TEMP        EQU     0x4C    ; Byte staging register for EEPROM_WRITE
MAX_ZONE_REACHED    EQU     0x4D    ; Highest zone reached this drink cycle (1-4)
ZONE1_MINS          EQU     0x4E    ; Minutes spent in Zone 1 this drink cycle
ZONE2_MINS          EQU     0x4F    ; Minutes spent in Zone 2 this drink cycle

; --- 7-segment display segment buffers (Bank 0, 0x52-0x57) ------------------
; Six buffers, one per digit.  Seg0 = leftmost digit, Seg5 = rightmost.
; Written by LOAD_SEGMENTS and LOAD_SEGMENTS_ZONE; read by display_isr.
Seg5                EQU     0x52    ; Rightmost  digit segment pattern
Seg4                EQU     0x53    ; 5th digit segment pattern
Seg3                EQU     0x54    ; 4th digit segment pattern
Seg2                EQU     0x55    ; 3rd digit segment pattern
Seg1                EQU     0x56    ; 2nd digit segment pattern
Seg0                EQU     0x57    ; Leftmost   digit segment pattern

; --- Zone 3/4 compliance flags (Bank 0, 0x58-0x59) --------------------------
ZONE3_MINS          EQU     0x58    ; Minutes spent in Zone 3 this drink cycle
ZONE4_FLAG          EQU     0x59    ; 1 if Zone 4 critical alarm was triggered

; NOTE: RECOVERY_OK (0x5A) and ZONE_SEC_CNT (0x5B) are defined in eeprom2.inc
; to guarantee they are declared in the one build path that always includes it.

; --- Zone threshold registers (Bank 0, 0x60-0x69) ----------------------------
TIMER_TOGGLE_DISPL  EQU     0x60    ; 1-second blink flag used by LOAD_SEGMENTS
ZONE_2BIT           EQU     0x61    ; Compact 2-bit zone code (unused placeholder)
ZONE1_THRESH        EQU     0x63    ; Zone 1 end boundary in minutes (default 60)
ZONE2_THRESH        EQU     0x64    ; Zone 2 end boundary in minutes (default 180)
ZONE3_THRESH        EQU     0x65    ; Zone 3 end boundary in minutes (default 240)
SET_ZONE            EQU     0x66    ; Working value being edited in Setting Mode
ZONE_SETTING_IDX    EQU     0x67    ; Index of zone currently being configured (1-4)
ZONE4_THRESH        EQU     0x68    ; Zone 4 end boundary in minutes (default 255)
PREV_ZONE           EQU     0x69    ; Zone value from the previous pass (change detect)

; --- Buzzer interval timing registers (Bank 0, 0x6A-0x6E) -------------------
BUZZ_PREV_TOG       EQU     0x6A    ; Previous TIMER_TOGGLE_BUZZER (edge detection)
BUZZ_SEC_CNT        EQU     0x6B    ; Seconds elapsed within current minute (0-59)
ZONE2_MIN_CNT       EQU     0x6C    ; Minutes elapsed in Zone 2 (beep at 15-min mark)
ZONE3_MIN_CNT       EQU     0x6D    ; Minutes elapsed in Zone 3 (beep at  5-min mark)
BEEP_ACTIVE         EQU     0x6E    ; 1 = currently in the 1-second audible beep window

; --- Software delay loop counters (Bank 0, 0x75-0x77) -----------------------
DELAY_S             EQU     0x75    ; Outer loop counter  for ~1000 ms delay
DELAY_MS            EQU     0x76    ; Middle loop counter for ~10 ms delay
DELAY_US            EQU     0x77    ; Inner loop counter  for ~500 us delay

; --- Timer1 software tick registers (Bank 0, 0x78-0x7B) ---------------------
TIMER_OVERFLOW_COUNTER  EQU 0x78   ; Counts Timer1 overflows (2 = 1 second)
TIMER_TOGGLE_BUZZER     EQU 0x79   ; Bit 0 flips every second  - drives buzzer on/off
TIMER_TOGGLE_DISP       EQU 0x7A   ; Bit 0 flips every second  - drives display blink
TIMER_TOGGLE_HALFSEC    EQU 0x7B   ; Bit 0 flips every 500 ms  - drives Zone 3 LED blink

; --- Misc general-purpose registers ------------------------------------------
LOOP_COUNT          EQU     0x2A    ; General-purpose countdown (button hold timer)
SEC_COUNT_5         EQU     0x2B    ; 5-second interval tracker (reserved for future use)
SEC_COUNT_15        EQU     0x2C    ; 15-second interval tracker (reserved for future use)

; --- BCD digit extraction scratch (Bank 0, 0x48-0x51) -----------------------
DIGIT_1             EQU     0x48    ; Units digit scratch
DIGIT_10            EQU     0x49    ; Tens digit scratch
DIGIT_100           EQU     0x50    ; Hundreds digit scratch
DIGIT_1000          EQU     0x51    ; Thousands digit scratch

; --- Common-bank index register (visible from all banks) ---------------------
DigitIndex          EQU     0x7F    ; Current display digit being multiplexed (0-5)

; --- Constant: dash segment pattern ------------------------------------------
DASH_SEG            EQU     b'11111110' ; Segment G only = centre dash character

; ==============================================================================
; RESET VECTOR  (hardware forces PC = 0x0000 on every reset / power-up)
; ==============================================================================
    ORG         0x00
    GOTO        begin               ; Skip vectors; jump to startup code

; ==============================================================================
; INTERRUPT VECTOR  (hardware forces PC = 0x0004 on any enabled interrupt)
; ==============================================================================
    ORG         0x04
    GOTO        ISR                 ; Jump to full interrupt handler

; ==============================================================================
; All .inc modules are added via #INCLUDE
; ==============================================================================
    #INCLUDE    <config.inc>          ; I/O port and PPS configuration
    #INCLUDE    <buzzer.inc>          ; CCP1 PWM buzzer + zone alarm control
    #INCLUDE    <delays.inc>          ; Blocking software delay routines
    #INCLUDE    <timer.inc>           ; Timer1 1-second tick generator
    #INCLUDE    <display.inc>         ; Timer0 7-segment multiplexer ISR
    #INCLUDE    <checkingzone.inc>    ; Zone classification and display prep
    #INCLUDE    <button.inc>          ; Button debounce and timestamp capture
    #INCLUDE    <RTC.inc>             ; DS1307 I2C driver and time arithmetic
    #INCLUDE    <SettingMode.inc>     ; Interactive zone threshold editor
    #INCLUDE    <eeprom.inc>          ; Low-level EEPROM read/write primitives
    #INCLUDE    <eeprom2.inc>         ; Circular log buffer + power-loss recovery
    #INCLUDE    <uart.inc>            ; EUSART1 Bluetooth transmission routines

; ==============================================================================
; INITIALIZATION 
; ==============================================================================
begin
    ; Configure all I/O pins, PPS routing, and interrupt enables.
    ; Must be called first - everything else touches hardware.
    CALL        init_ports

    ; Pre-load ZONE = 1 so process_zones does not cascade to Zone 4
    ; before the RTC has produced its first 1 Hz tick.
    BANKSEL     ZONE
    MOVLW       0x01
    MOVWF       ZONE

    ; Clear all per-cycle compliance counters.
    ; If these are left non-zero from a previous power cycle, the
    ; first EEPROM record would contain garbage zone-time data.
    BANKSEL     MAX_ZONE_REACHED
    CLRF        MAX_ZONE_REACHED     ; No zone reached yet this cycle
    CLRF        ZONE4_FLAG           ; Zone 4 alarm not yet triggered
    BANKSEL     ZONE1_MINS
    CLRF        ZONE1_MINS
    CLRF        ZONE2_MINS
    BANKSEL     ZONE3_MINS
    CLRF        ZONE3_MINS

    ; Load default zone threshold values in minutes.
    ; These can be overridden by the user via Setting Mode (long press).
    MOVLW       d'60'
    BANKSEL     ZONE1_THRESH
    MOVWF       ZONE1_THRESH        ; Zone 1: safe window ends at 60 min
    MOVLW       d'180'
    BANKSEL     ZONE2_THRESH
    MOVWF       ZONE2_THRESH        ; Zone 2: mild overdue ends at 180 min
    MOVLW       d'240'
    BANKSEL     ZONE3_THRESH
    MOVWF       ZONE3_THRESH        ; Zone 3: moderate overdue ends at 240 min
    MOVLW       d'255'
    BANKSEL     ZONE4_THRESH
    MOVWF       ZONE4_THRESH        ; Zone 4: critical (255 min = effectively unlimited)

    ; Initialise DS1307 RTC:
    ;   configure_RTC   - set SSP2 baud rate and enable I2C master mode
    ;   writing_the_date- write the hard-coded initial date/time
    ;   CONFIGURE_SQW   - enable 1 Hz square wave on SQW pin -> INTF edge
    CALL        configure_RTC
    CALL        writing_the_date
    CALL        CONFIGURE_SQW
    
    ; Initialise EUSART1 for ZS-040 Bluetooth at 9600 baud
    CALL        UART_INIT               

    ; Capture a placeholder timestamp so T_L is never uninitialised.
    CALL        SET_FIXED_TIMESTAMP

    ; Start hardware peripherals.
    CALL        init_timer1         ; Timer1: 1-second tick, toggle flags
    CALL        init_buzzer_PWM     ; Timer2 + CCP1: buzzer PWM framework
    CALL        init_display        ; Timer0: 1 ms ISR for 7-seg mux
    CALL        load_display_test   ; Show "HELLO" splash on power-up
    CALL        display_isr         ; Render first digit immediately

    ; Read and validate the EEPROM circular buffer write pointer.
    CALL        INIT_EEPROM_SYSTEM

    ; Attempt to recover the last drink timestamp from the dedicated
    ; power-loss recovery slot (EEPROM 0x01-0x04).
    ; If valid data exists, RECOVERY_OK is set to 1 and T_L is rebuilt.
    CALL        RESTORE_FROM_EEPROM

    ; Branch based on whether valid recovery data was found.
    BANKSEL     RECOVERY_OK
    MOVF        RECOVERY_OK, W
    BTFSS       STATUS, Z           ; Z=1 means RECOVERY_OK=0 (no data)
    GOTO        Resume_From_Recovery ; Non-zero: valid recovery - skip wait

    ; ---- No valid recovery data: wait for the user's first press ----
    CALL        Wait_For_Button     ; Block until RE0 goes HIGH
    CALL        RTC_Read_Time       ; Read current RTC time immediately
    CALL        SET_FIXED_TIMESTAMP ; Record that time as the drink timestamp
    CALL        SAVE_RECOVERY_SLOT  ; Persist timestamp to EEPROM recovery slot

    ; Wait for RE0 to be fully released before entering the main loop.
Startup_Release
    BANKSEL     PORTE
    BTFSC       PORTE, 0            ; Skip if LOW (released)
    GOTO        Startup_Release     ; Still HIGH - keep waiting
    GOTO        MAIN_LOOP

    ; ---- Power-loss recovery path --------------------------------
    ; T_L has already been rebuilt by RESTORE_FROM_EEPROM.
    ; Compute the current elapsed time and zone immediately so the
    ; display and alarms reflect where we actually are.
Resume_From_Recovery
    CALL        LOAD_SEGMENTS       ; show last known display values right away
    CALL        RTC_Read_Time       ; Get fresh time from DS1307
    CALL        UPDATE_T_NOW        ; Convert to total minutes in T_NOW
    CALL        GET_ELAPSED_TIME    ; ELAPSED = T_NOW - T_L
    CALL        DETERMINE_ZONE      ; Classify elapsed time -> ZONE
    CALL        PREPARE_DISPLAY     ; Compute DISP_HH/MM/SS countdown
    CALL        LOAD_SEGMENTS       ; Write segment patterns to Seg0-5
    GOTO        MAIN_LOOP

; ==============================================================================
; INTERRUPT SERVICE ROUTINE
; Timer0 overflow is handled here. The RTC 1 Hz edge (INTF) is
; intentionally polled in the main loop rather than handled in the ISR, keeping
; ISR call depth shallow and avoiding stack overflow on the PIC16's 16-level stack.
; ==============================================================================
ISR
    BANKSEL     PIR0
    BTFSS       PIR0, TMR0IF        ; Is the Timer0 overflow flag set?
    GOTO        ISR_Done            ; No - spurious interrupt, exit

    ; Refresh one digit of the 7-segment display (~1 ms per call).
    CALL        display_isr

    BANKSEL     PIR0
    BCF         PIR0, TMR0IF        ; Clear Timer0 flag!

ISR_Done
    RETFIE                          ; Return and re-enable GIE atomically

; ==============================================================================
; MAIN LOOP
; Runs continuously after startup.
;   timer1_run   - polls Timer1 overflow; generates 500 ms and 1 s tick flags.
;   process_zones- applies buzzer/LED state for the current zone.
;   INTF block   - on each 1 Hz RTC edge, updates time, zone, and display.
;   Check_Button - if RE0 is HIGH, handles a press event.
; ==============================================================================
MAIN_LOOP
    ; Update software timing flags (TIMER_TOGGLE_BUZZER, _HALFSEC, _DISPL).
    ; Must be called every loop pass so buzzer and LED intervals are correct.
    CALL        timer1_run

    ; Apply buzzer tone and LED state for the current zone.
    ; Reads ZONE (set by last DETERMINE_ZONE call) and the toggle flags
    ; set by timer1_run to produce the correct intermittent beep pattern.
    CALL        process_zones

    ; Has the DS1307 produced a 1 Hz falling edge on SQW?
    ; PIR0,INTF is set by hardware on the configured edge; cleared manually.
    BANKSEL     PIR0
    BTFSS       PIR0, INTF          ; Skip next if INTF is set
    GOTO        Check_Button        ; Not set - no RTC tick yet

    ; RTC tick received: read time, recalculate elapsed and zone.
    CALL        RTC_Read_Time       ; Read SS/MM/HH from DS1307 via I2C
    CALL        UPDATE_T_NOW        ; T_NOW = hours*60 + minutes
    CALL        GET_ELAPSED_TIME    ; ELAPSED = T_NOW - T_L (midnight-safe)
    CALL        DETERMINE_ZONE      ; Classify ELAPSED -> ZONE, REMAINING
    CALL        UPDATE_ZONE_TRACKING ; Update per-zone minute counters
    CALL        PREPARE_DISPLAY     ; Compute HH:MM:SS countdown
    CALL        LOAD_SEGMENTS       ; Write segment patterns to Seg0-5
    CALL        SAVE_DISPLAY_STATE  ; persist ZONE/DISP_HH/DISP_MM for power-loss recovery

    BANKSEL     PIR0
    BCF         PIR0, INTF          ; Clear INTF so next edge can re-arm it

Check_Button
    ; Is the hydration button (RE0, active-HIGH) currently pressed?
    BANKSEL     PORTE
    BTFSC       PORTE, 0            ; Skip if LOW (not pressed)
    CALL        BUTTON_PRESS        ; HIGH = pressed; handle the event

    BANKSEL     PORTE
    BTFSS       PORTE, 1            ; skip if RE1=1 (idle, not pressed)
    CALL        BT_DUMP_EEPROM      ; RE1=0 (active-low) => dump all records to Bluetooth
    
    GOTO        MAIN_LOOP           ; Repeat forever

    END                             ; Assembler directive - must be last line