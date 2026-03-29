; PIN ASSIGNMENT
; TRISx: Input (1), Output (0)
; ANSELx: Analog (1), Digital (0) 
; PORTA 
;	RA0 - Output (Digital) : 7-seg Time-Mux LSB
;	RA1 - Output (Digital) : 7-seg Time-Mux
;	RA2 - Output (Digital) : 7-seg Time-Mux
;	RA3 - Output (Digital) : 7-seg Time-Mux
;	RA4 - Output (Digital) : 7-seg Time-Mux
;	RA5 - Output (Digital) : 7-seg Time-Mux MSB

;   PORTB
;	RB1 - Input (Digital):   RTC  
;	RB2 - Input (Digital):   RTC
;	RB5 - Output (Digital): Active-high LED (GREEN) : Transmitting - ON    
    
;   PORTC	
;	RC2 - BUZZER OUTPUT: Digital
;	Test: RC3 - Input (Digital): DIP Pin 1  (LSB)
;	Test: RC4 - Input (Digital): DIP Pin 2  (MSB)   
;	Test: RC5 - Input (Digital): DIP Pin 4   (Toggle)
;	RC6 - Output (Digital): UART TX (To Bluetooth RXD)
;	RC7 - Input (Digital): UART RX (From Bluetooth TXD)
    
    
;   PORTD
;	RD0 - Output (Digital): 7-SEG A	
;	RD1 - Output (Digital): 7-SEG B
;	RD2 - Output (Digital): 7-SEG C
;	RD3 - Output (Digital): 7-SEG D
;	RD4 - Output (Digital): 7-SEG E
;	RD5 - Output (Digital): 7-SEG F
;	RD6 - Output (Digital): 7-SEG G
;	RD7 - Output (Digital): 7-SEG DP
    
    
;   PORTE
;	RE0 - Input (Digital): Reset
;	RE1 - Input (Digital): Active-low LOG FLUID
    
;   INTCON
;	bit 0 - 1 
;	bit 6 - 1
;	bit 7 - 1
    
init_ports    
;   PORTA
    BANKSEL TRISA
    CLRF TRISA		; All pins output
    BANKSEL ANSELA
    CLRF ANSELA         ; All pins digital

;   PORT B
    BANKSEL LATB
    MOVLW B'00000110'
    MOVWF LATB		; RB1 = 1, RB2=1, RB5=0
    BANKSEL ANSELB	
    CLRF ANSELB		; Make all PORTB pins digital
    
;   PORTC
    BANKSEL TRISC
    MOVLW B'10111000'	 ;RC2=0, RC3=1, RC4=1, RC5=1, RC6=0, RC7=1
    MOVWF TRISC
    BANKSEL ANSELC
    CLRF ANSELC		 ; Make all PORTC pins digital
    
;   PORTD - 7 SEG
    BANKSEL TRISD
    CLRF TRISD		 ; Make all PORTD pins outputs
    BANKSEL ANSELD
    CLRF ANSELD		 ; Make all PORTD pins digital
    BANKSEL LATD		    
    CLRF LATD		 ; Turn ON 7-Seg
    
;   PORTE
    BANKSEL TRISE
    MOVLW B'00000011'	 ; Set RE0 & RE1 to input
    MOVWF TRISE
    BANKSEL ANSELE
    CLRF ANSELE		 ; Make all PORTE pins digital
    
;Interupt Enable
;    BANKSEL INTCON
;    MOVLW B'11000001'	 
;    MOVWF INTCON
    
    
    RETURN
    
    
    