;   Buzzer Config 
;   Pin RC2 

    
;   Driving Circuit
;   Speaker Resistance = 8ohms , V/R = 625mA
;   Maximum Pin output current = 25mA, 
;   NPN Transistor 2N4401: Ic = B x Ib
;   Ib = (5V - 0.7V) / 1k ? 4.3 mA

;   Audible Frequencies 20hz- 20Hz
;   For 4MHz Oscillator, each instruction cycle is 1µs:
;   Output Sound at 1kHz
;   Therefore frequency divider -> Period = 1ms
;   Toggle High: 0.5ms  (500 instruction cycles each)
;   Toggle Low: 0.5ms  (500 instruction cycles each)
    
    
;   Using Timer2 with CCP module for pulse generation in PWM mode
;   1kHz
;   Programmable Prescalar 1:4 
;   PWM Period = [(T2PR) + 1] x 4 x TOSC x (TMR2 Prescale Value)
;	0.001s = [(T2PR) +1] x 4 x (1/4,000,000) x (4)
;   T2PR = 249  
    
;   500Hz 
;   Programmable Prescalar 1:4 
;   PWM Period = [(T2PR) + 1] x 4 x TOSC x (TMR2 Prescale Value)
;	0.001s = [(T2PR) +1] x 4 x (1/4,000,000) x (4)
;   T2PR = 125  
    
    
;   Programmable Prescalar 1:8 
;   PWM Period = [(T2PR) + 1] x 4 x TOSC x (TMR2 Prescale Value)
;	0.001s = [(T2PR) +1] x 4 x (1/4,000,000) x (4)
;   T2PR = 249  
    
    
;   T2CON REGISTER 
;	Bit 7: 1 (ON) 
;	Bit 6-4: 010 (1:4)
    
;    CCP1CON REGISTER 
;	Bit 7: 1 CCP1 is enabled 
;	Bit 4: 0 Right Aligned FMT	
;	Bit 3-0: 1111  PWM Mode	
    
;   PWM DUTY CYLE CCPRxH:CCPRxL (500)
;    bits 9:8 = 01 7:0 = 1111 0100
;    CCPR1H = 00000001
;    CCPR1L = 11110100
    
;    PERIPHERAL PIN SELECT OUTPUT: RxyPPS REGISTER 
;    RB5PPS Bits 5-0 = 0x09
    
;    T2CLKCON REGISTER
;    Bit 3-0; 0001 = FOSC/4
    
;   SETUP FOR PWM OPERATION
;   1. RxyPPS REGISTER -> Route CCP1 to RC2
;   2. PR2 REGISTER
;   3. CCPR1H:CCPR1L
;   4. CCP1CON REGISTER
;   5. T2CLKCON, T2CON
;   6. CCP1CON CLR bit 7
;    
;   Buzzer Config 
;   Pin 38 : RB5 
;   Output logic based on hydration Zones (1-4)

;   Driving Circuit
;   Speaker Resistance = 8ohms , V/R = 625mA
;   Maximum Pin output current = 25mA, 
;   NPN Transistor 2N4401: Ic = B x Ib
;   Ib = (5V - 0.7V) / 1k ? 4.3 mA

;   PWM SETUP MATH (4MHz OSC)
;   Zone 2 (500Hz): Period 2ms. Prescaler 1:8, PR2 = 249
;   Zone 3 (1000Hz): Period 1ms. Prescaler 1:4, PR2 = 249
;   Zone 4 (2000Hz): Period 0.5ms. Prescaler 1:4, PR2 = 124

;   T2CON REGISTER 
;	Bit 7: Timer2 ON (1) / OFF (0)
;	Bit 6-4: Prescaler (010 = 1:4, 011 = 1:8)
    
;   CCP1CON REGISTER 
;	Bit 7: CCP1 Enable (1) / Disable (0)
;	Bit 3-0: 1111 (PWM Mode)

init_buzzer_PWM
    
    BANKSEL TRISC
    BCF     TRISC, 2        ; RC2 as Output
    
    BANKSEL ANSELC
    BCF     ANSELC, 2       ; RC2 as Digital (Crucial for CCP1)
    
    
    BANKSEL RC2PPS
    MOVLW   0x09            ; Route CCP1 to RC2
    MOVWF   RC2PPS
    
    BANKSEL T2CLKCON
    MOVLW   b'00000001'     ; FOSC/4
    MOVWF   T2CLKCON
    
    BANKSEL CCP1CON 
    MOVLW   b'00001111'     ; Bit 7=0 Disable by default, Bit 4=0 (Right Align), Bits 3-0=1111 (PWM Mode)
    MOVWF   CCP1CON
    RETURN
    
    RETURN

;   Input: ZONE_2BIT (0-3)
;   Process: Use lookup table to branch to active Zone logic
process_zones
    ; --- TEST OVERRIDE: FORCING ZONE 2 ---
    BANKSEL ZONE_2BIT
    MOVLW   d'3'            ; CHANGE THIS NUMBER:
                            ; d'0' = OFF (Zone 1)
                            ; d'1' = 500Hz (Zone 2)
                            ; d'2' = 1000Hz (Zone 3)
                            ; d'3' = 2000Hz (Zone 4)
    MOVWF   ZONE_2BIT       ; Force Zone 2 active for testing
    
    
    MOVF    ZONE_2BIT, W
    ANDLW   0x03            ; Ensure 2-bit range
    ADDWF   PCL, F
    GOTO    Zone_1_Alarm_Control
    GOTO    Zone_2_Alarm_Control
    GOTO    Zone_3_Alarm_Control
    GOTO    Zone_4_Alarm_Control

;   Zone_1_Alarm_Control
;   Step 1: Confirm Zone 1 active
;   Step 2: Force buzzer output OFF
Zone_1_Alarm_Control
    BANKSEL CCP1CON
    BCF     CCP1CON, 7      ; No PWM
    RETURN

;   Zone_2_Alarm_Control
;   Step 1: Confirm Zone 2 active
;   Step 2: Configure PWM frequency to 500 Hz
;   Step 3-7: Toggle buzzer based on 15-minute interval flag
Zone_2_Alarm_Control
    ; Config 500Hz
    BANKSEL T2CON
    MOVLW   b'10110000'     ; 1:8 Prescaler
    MOVWF   T2CON
    BANKSEL T2PR
    MOVLW   D'249'
    MOVWF   T2PR
    BANKSEL TMR2           
    CLRF    TMR2
    BANKSEL CCPR1H
    MOVLW   0x01            ; 50% Duty Cycle
    MOVWF   CCPR1H
    MOVLW   0xF4
    MOVWF   CCPR1L
    
    BANKSEL TIMER_TOGGLE_BUZZER
    BTFSS TIMER_TOGGLE_BUZZER , 0   
;   BANKSEL ZONE2_BUZZER_TOGGLE
;   BTFSS   ZONE2_BUZZER_TOGGLE, 0
    GOTO    buzz_off
    GOTO    buzz_on

;   Zone_3_Alarm_Control
;   Step 1: Confirm Zone 3 active
;   Step 2: Configure PWM frequency to 1000 Hz
;   Step 3-7: Toggle buzzer based on 5-minute interval flag
Zone_3_Alarm_Control
    ; Config 1000Hz
    BANKSEL T2CON
    MOVLW   b'10100000'     ; 1:4 Prescaler
    MOVWF   T2CON
    BANKSEL T2PR
    MOVLW   D'249'
    MOVWF   T2PR
    BANKSEL TMR2           
    CLRF    TMR2
    BANKSEL CCPR1H
    MOVLW   0x01
    MOVWF   CCPR1H
    MOVLW   0xF4
    MOVWF   CCPR1L
    
    BANKSEL TIMER_TOGGLE_BUZZER
    BTFSS TIMER_TOGGLE_BUZZER , 0   
;    BANKSEL ZONE3_BUZZER_TOGGLE
;    BTFSS   ZONE3_BUZZER_TOGGLE, 0
    GOTO    buzz_off
    GOTO    buzz_on

;   Zone_4_Alarm_Control
;   Step 1: Confirm Zone 4 active
;   Step 2: Configure PWM frequency to 2000 Hz
;   Step 3: Check acknowledge button (RE1)
;   Step 4-8: Repeat 5-minute alarm cycle or toggle nonstop
Zone_4_Alarm_Control
    ; Step 3: Check Button state
    BANKSEL PORTE
    BTFSS   PORTE, 1        ; If pressed (Low)
    GOTO    alarm_silence

    ; Config 2000Hz
    BANKSEL T2CON
    MOVLW   b'10100000'     ; 1:4 Prescaler
    MOVWF   T2CON
    BANKSEL T2PR
    MOVLW   D'124'
    MOVWF   T2PR
    BANKSEL TMR2           
    CLRF    TMR2
    BANKSEL CCPR1H
    MOVLW   0x00
    MOVWF   CCPR1H
    MOVLW   0xFA
    MOVWF   CCPR1L
    
    BANKSEL TIMER_TOGGLE_BUZZER
    BTFSS TIMER_TOGGLE_BUZZER , 0   

;    BANKSEL ZONE4_BUZZER_TOGGLE
;    BTFSS   ZONE4_BUZZER_TOGGLE, 0
    GOTO    buzz_off
    GOTO    buzz_on

buzz_on
    BANKSEL T2CON
    BSF     T2CON, 7
    BANKSEL CCP1CON
    BSF     CCP1CON, 7
    RETURN

buzz_off
    BANKSEL CCP1CON
    BCF     CCP1CON, 7
    RETURN

alarm_silence
    BANKSEL ZONE_2BIT
    CLRF    ZONE_2BIT       ; Reset to Zone 1
    BANKSEL CCP1CON
    BCF     CCP1CON, 7
    RETURN