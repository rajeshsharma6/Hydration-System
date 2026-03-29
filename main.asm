;WORKING MAIN
LIST    p=PIC16F18877		
    #INCLUDE <p16f18877.inc>
    
    ; CONFIG1
    __CONFIG _CONFIG1, _FEXTOSC_HS & _RSTOSC_EXT1X & _CLKOUTEN_OFF & _CSWEN_OFF & _FCMEN_OFF
    ; CONFIG2
    __CONFIG _CONFIG2, _MCLRE_ON & _PWRTE_OFF & _LPBOREN_OFF & _BOREN_OFF & _BORV_LO & _ZCD_OFF & _PPS1WAY_OFF & _STVREN_ON
    ; CONFIG3
    __CONFIG _CONFIG3, _WDTCPS_WDTCPS_31 & _WDTE_OFF & _WDTCWS_WDTCWS_7 & _WDTCCS_SC
    ; CONFIG4
    __CONFIG _CONFIG4, _WRT_OFF & _SCANE_not_available & _LVP_ON
    ; CONFIG5
    __CONFIG _CONFIG5, _CP_OFF & _CPD_OFF
    
; Common   
 

DELAY_S	       EQU 0x75
DELAY_MS       EQU 0x76
DELAY_US       EQU 0x77
TIMER_OVERFLOW_COUNTER EQU 0x78
TIMER_TOGGLE_BUZZER    EQU 0x79 

	   
; New Timing Control Flags (Common RAM)
ZONE_2BIT              EQU 0x7A ; Current Hydration Zone (0-3)
ZONE2_BUZZER_TOGGLE    EQU 0x7B ; 1s  flag
ZONE3_BUZZER_TOGGLE    EQU 0x7C ; 5s  flag
ZONE4_BUZZER_TOGGLE    EQU 0x7D ; Non-stop toggle
    
    
; 0x7F is the last available common byte
SEC_COUNT_5     EQU 0x2B ; Tracks 5s interval
SEC_COUNT_15    EQU 0x2C ; Tracks 15s interval



DIGIT_1000     EQU 0x26    
DIGIT_100      EQU 0x27    
DIGIT_10       EQU 0x28    
DIGIT_1        EQU 0x29
	
LOOP_COUNT     EQU 0x2A
	   
 
    ORG 0x00
    GOTO begin
 
    #INCLUDE <buzzer.inc>
    #INCLUDE <config.inc>
    #INCLUDE <delays.inc>
    #INCLUDE <timer.inc>
    
    
;    ORG 0x04
;    goto isrpoll
;    
;isrpoll
;    NOP
;    retfie
;	

begin
    CALL    init_ports      
    CALL    init_buzzer_PWM
    CALL    init_timer1

    
MAIN_LOOP


    CALL    timer1_run	    ; TIMER_TOGGLE (BUZZER and UART) from 0 to 1 every second
    CALL    process_zones
    
    GOTO    MAIN_LOOP       
    
    END