; ==============================================================================
; FILE    : eeprom.inc
; PROJECT : Hydration Monitoring System
; AUTHOR  : Annelisse Silva
;
; DESCRIPTION
; -----------
; Low-level EEPROM read and write primitives for the PIC16F18877.
;
; The PIC16F18877 has 256 bytes of internal EEPROM, accessed through the
; NVM (Non-Volatile Memory) register block. EEPROM occupies the NVM address
; range starting at 0xF000 (NVMADRH = 0xF0, NVMADRL = byte offset 0x00-0xFF).
;
; EEPROM_READ  : Read one byte from a given address into W.
; EEPROM_WRITE : Write one byte (in W) to the address in EE_ADDR_L.
;
; NVM WRITE UNLOCK SEQUENCE
; --------------------------
; To protect against accidental writes, the PIC requires a specific three-step
; sequence before every write. Any interruption resets the sequence silently:
;   1. Write 0x55 to NVMCON2
;   2. Write 0xAA to NVMCON2
;   3. Set NVMCON1,WR to start the write
; Global interrupts must be disabled during steps 1-3 to ensure no ISR fires
; between the writes and corrupts the sequence.
; After WR is set, the hardware performs the write automatically (~4 ms) and
; then clears the WR bit. The firmware busy-waits for WR to clear.
;
; WHY EE_ADDR_L IS A REGISTER RATHER THAN PASSED IN W
; ----------------------------------------------------
; EEPROM_WRITE receives the data byte in W. If the address were also passed
; in W, one of the two values would need to be saved first, complicating all
; call sites. Using a dedicated RAM variable (EE_ADDR_L) separates concerns:
; the caller sets EE_ADDR_L, then calls EEPROM_WRITE with data in W.
; ==============================================================================

; ------------------------------------------------------------------------------
; EEPROM_READ
; Read one byte from EEPROM.
; Input  : W = lower 8 bits of EEPROM address (0x00 to 0xFF)
; Output : W = data byte at that address
; ------------------------------------------------------------------------------
EEPROM_READ
    BANKSEL     NVMADRL
    MOVWF       NVMADRL             ; Load lower address byte
    MOVLW       0xF0                ; EEPROM base: NVMADRH is always 0xF0
    MOVWF       NVMADRH

    ; Select EEPROM address space and initiate a read.
    ; The RD bit is set; hardware completes the read in the same cycle.
    BANKSEL     NVMCON1
    BSF         NVMCON1, NVMREGS    ; Select EEPROM / config space
    BSF         NVMCON1, RD         ; Initiate read (self-clearing)

    MOVF        NVMDATL, W          ; Return data byte in W
    RETURN

; ------------------------------------------------------------------------------
; EEPROM_WRITE
; Write one byte to EEPROM.
; Input  : W = data byte to write
;          EE_ADDR_L = lower 8 bits of target EEPROM address
; Note   : This is a blocking call; it polls until the hardware write completes.
; ------------------------------------------------------------------------------
EEPROM_WRITE
    ; Save data byte to Bank 0 scratch before switching banks.
    BANKSEL     EE_DATA_TEMP
    MOVWF       EE_DATA_TEMP

    ; Load target address from EE_ADDR_L into NVM address registers.
    BANKSEL     EE_ADDR_L
    MOVF        EE_ADDR_L, W        ; Read EE_ADDR_L (Bank 0)
    BANKSEL     NVMADRL
    MOVWF       NVMADRL             ; Store lower address in NVM bank
    MOVLW       0xF0
    MOVWF       NVMADRH             ; EEPROM base address high byte

    ; Load data byte into NVM write latch.
    BANKSEL     EE_DATA_TEMP
    MOVF        EE_DATA_TEMP, W     ; Retrieve saved data (Bank 0)
    BANKSEL     NVMDATL
    MOVWF       NVMDATL             ; Stage data for writing

    ; Prepare NVM control: select EEPROM space and enable writes.
    BANKSEL     NVMCON1
    BSF         NVMCON1, NVMREGS    ; Target EEPROM
    BSF         NVMCON1, WREN       ; Enable write (required before unlock)

    ; MANDATORY NVM UNLOCK SEQUENCE - interrupts must be off.
    BCF         INTCON, GIE         ; Disable all interrupts

    MOVLW       0x55
    MOVWF       NVMCON2             ; Unlock key byte 1
    MOVLW       0xAA
    MOVWF       NVMCON2             ; Unlock key byte 2
    BSF         NVMCON1, WR         ; Initiate write (hardware clears WR when done)

    BSF         INTCON, GIE         ; Re-enable interrupts after WR is set

    ; Busy-wait for the hardware to finish writing (~4 ms typical).
Wait_Write
    BANKSEL     NVMCON1             ; Ensure correct bank - ISR (BSR=0) can fire during wait
    BTFSC       NVMCON1, WR         ; Wait for hardware to clear WR bit
    GOTO        Wait_Write

    ; Disable write enable as a safety measure after every write.
    BCF         NVMCON1, WREN
    RETURN