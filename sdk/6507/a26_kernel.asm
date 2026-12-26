; a26_kernel.asm - cycle-exact helpers of the VCS Studio 6507 kernel.
;
; Included after the C code of bank 0 by cc2600, so ALIGN is allowed. Fast
; fetch is on while these run: every "lda #n" with n <= $23 reads datastream
; n. That is used on purpose (lda #9 = band stream, lda #$20 = DSCOMM); any
; other small constant goes through LDX/LDY, or fast fetch is turned off.
;
; (c) 2026 JCV Games
; SPDX-License-Identifier: GPL-3.0-or-later

A26_SWACNT  = $0281
A26_SWCHA   = $0280
A26_SETMODE = $1FF2

        ALIGN 256

; ----------------------------------------------------------------------------
; a26_draw_bands - the visible part of the frame: a list of bands
; read from the band stream (DS9), until a height of 0.
;
; Normal band record: height, 0, NUSIZ0, NUSIZ1, REFP0, REFP1, coarse0, HMP0,
; coarse1, HMP1, object, [coarse, HM]   (object 0 = none, 2/3/4 = M0/M1/BL)
;   setup line   read the record (fits in one line after a body line)
;   [M line]     reposition M0, M1 or the ball (Space Hive BAND3)
;   P0 line      WSYNC  HMP0 3  loads 9  loop 8+5n  RESP0 11+5n
;   P1 line      same shape for P1; n = 1..12, pixel 15n - 30
;   body lines   HMOVE, GRP0, GRP1, COLUP0, PF1, COLUP1, PF2,
;                [ENAM0, ENAM1, ENABL], HMCLR, AUDV0 <- AMPLITUDE
; The M line: WSYNC  HMxx 4  load 7  loop 6+5n  RESxx 10+5n (pixel 15n - 34).
;
; Text band record: height, 1, color. 48-pixel line (Space Hive TEXT): six
; bytes per line from DS10 in the order D0 D1 D2 D4 D5 D3, three close
; copies of P0 and P1 with vertical delay, positioned at fixed cycles.
;   setup line, position line, HMOVE line, height lines, trailer line
; ----------------------------------------------------------------------------
A26_AMPL = $23

; Kernel options (A26_MISSILES, A26_LINE_COLORS, A26_ASYM, A26_PADDLES,
; A26_KEYPAD), written by `a26 build` from project.toml.
        INCLUDE "build/a26_config.asm"

; One body line. Write order and the cycle each write ends on:
;   symmetric   HMOVE 3 GRP0 8 GRP1 13 COLUP0 18 [COLUBK 23] PF1 23/28
;               COLUP1 28/33 PF2 33/38 [COLUPF 43] [ENAM0 ENAM1 ENABL +15]
;   asymmetric  HMOVE 3 GRP0 8 GRP1 13 PF0 18 PF1 23 COLUP0 28 COLUP1 33
;               PF2 38 PF0 43 PF1 48 PF2 53   (right half after left; PF1
;               has to be there before pixel 16, which is cycle 28)
; then HMCLR, AUDV0 <- AMPLITUDE, [paddle samples], DEY/BNE.
        MAC A26_BODY_LINE
        sta WSYNC
        sta HMOVE
        IF A26_ASYM
        lda #0
        sta GRP0                ; 8
        lda #1
        sta GRP1                ; 13
        lda #13
        sta PF0                 ; 18
        lda #3
        sta PF1                 ; 23
        lda #2
        sta COLUP0              ; 28 (pixels 8-15 keep the color of the line above)
        lda #4
        sta COLUP1              ; 33
        lda #5
        sta PF2                 ; 38
        lda #14
        sta PF0                 ; 43 right half
        lda #15
        sta PF1                 ; 48
        lda #16
        sta PF2                 ; 53
        ELSE
        lda #0
        sta GRP0                ; 8
        lda #1
        sta GRP1                ; 13
        lda #2
        sta COLUP0              ; 18
        IF A26_LINE_COLORS
        lda #12
        sta COLUBK              ; 23
        ENDIF
        lda #3
        sta PF1                 ; 23/28
        lda #4
        sta COLUP1              ; 28/33
        lda #5
        sta PF2                 ; 33/38
        IF A26_LINE_COLORS
        lda #11
        sta COLUPF              ; 43: pixels 61 and up
        ENDIF
        IF A26_MISSILES
        lda #6
        sta ENAM0
        lda #7
        sta ENAM1
        lda #8
        sta ENABL               ; 48/58
        ENDIF
        ENDIF
        sta HMCLR
        lda #A26_AMPL
        sta AUDV0
        IF A26_PADDLES > 0
        lda INPT0
        sta DSWRITE             ; one sample per body line, ARM finds the edge
        ENDIF
        IF A26_PADDLES > 1
        lda INPT1
        sta DSWRITE
        ENDIF
        ENDM

; Text and logo lines: 48 pixels, six bytes in the order D0 D1 D2 D4 D5 D3
; (Space Hive TEXT segment). {1} = 1 reads a color first (LOGO segment).
        MAC A26_TEXT_LINE
.tl{1}  sta WSYNC
        lda #A26_AMPL
        sta AUDV0               ; 5
        IF {1}
        lda #10
        sta COLUP0
        sta COLUP1              ; 13
        nop                     ; 15
        ELSE
        nop
        nop
        nop
        nop
        nop                     ; 15
        ENDIF
        lda #10
        sta GRP0                ; 20  D0
        lda #10
        sta GRP1                ; 25  D1
        lda #10
        sta GRP0                ; 30  D2
        lda #10
        tax                     ; 34  D4
        lda #10
        tay                     ; 38  D5
        lda #10                 ; 40  D3
        nop                     ; 42
        sta GRP1                ; 45
        stx GRP0                ; 48
        sty GRP1                ; 51
        sta GRP0                ; 54
        dec a26_h               ; 59
        bne .tl{1}              ; 62
        ENDM

        ALIGN 256
a26_draw_bands SUBROUTINE
; Every record is read at the start of a fresh line (the body loop ends
; its last line with WSYNC), so a band costs the same lines whatever the
; length of the body line before it.
.next   lda #9
        bne .band
        ldx #5                  ; height 0: end of the list. The delay puts
.pad    dex                     ; the overscan timer half a line away from
        bne .pad                ; the line edge (OVERSCAN_TIM is one less)
        rts
.band   sta a26_h
        lda #9
        beq .normal
        sta a26_t0              ; 1 text, 2 logo
        jmp .text
.normal lda #9
        sta NUSIZ0
        lda #9
        sta NUSIZ1
        lda #9
        sta REFP0
        lda #9
        sta REFP1
        lda #9
        sta a26_c0
        lda #9
        sta a26_t0              ; HMP0
        lda #9
        sta a26_c1
        lda #9
        sta a26_t1              ; HMP1
        lda #9
        beq .players            ; no missile/ball line
        tax                     ; object 2..4
        lda #9
        tay                     ; coarse
        lda #9                  ; HM
        sta WSYNC               ; ---- M line
        sta HMP0,x              ; 4
        lda a26_t0              ; 7
.pm     dey
        bne .pm                 ; 6 + 5n
        sta RESP0,x             ; 10 + 5n
        jmp .p0line
.players
        lda a26_t0
.p0line sta WSYNC               ; ---- P0 line
        sta HMP0                ; 3
        lda a26_t1              ; 6
        ldx a26_c0              ; 9
.p0     dex
        bne .p0                 ; 8 + 5n
        sta RESP0               ; 11 + 5n
        sta WSYNC               ; ---- P1 line
        sta HMP1                ; 3
        ldx a26_c1              ; 6
        ldy a26_h               ; 9
.p1     dex
        bne .p1                 ; 8 + 5n
        sta RESP1               ; 11 + 5n
.body   A26_BODY_LINE
        dey
        bne .body
        sta WSYNC               ; ends the last body line (71 cycles at most)
        jmp .next

.text   lda #9                  ; color
        sta WSYNC               ; ---- position line
        sta COLUP0              ; 3
        sta COLUP1              ; 6
        ldx #0
        stx PF1                 ; 11
        stx PF2                 ; 14
        stx GRP0                ; 17
        stx GRP1                ; 20
        ldx #3
        stx NUSIZ0              ; 25
        stx NUSIZ1              ; 28
        stx REFP0               ; 31 (bit 3 clear: not reflected)
        stx REFP1               ; 34
        stx.w PF0               ; 38 (3 has no PF0 bits: clears it)
        sta RESP0               ; 41
        sta RESP1               ; 44
        ldx #$10
        stx HMP1                ; 49
        ldx #0
        stx HMP0                ; 54
        stx ENAM0
        stx ENAM1
        stx ENABL               ; 63
        inx
        stx VDELP0
        stx VDELP1              ; 71
        sta WSYNC               ; ---- HMOVE line
        sta HMOVE
        lda a26_t0
        cmp #2
        bne .words
        jmp .logo
.words  A26_TEXT_LINE 0
        jmp .trailer
.logo   A26_TEXT_LINE 1
.trailer
        sta WSYNC               ; ---- trailer line
        ldx #0
        stx GRP0
        stx GRP1
        stx GRP0
        stx VDELP0
        stx VDELP1
        stx HMCLR
        ldx a26_pf0             ; the text cleared it (0 with 40 columns)
        sta WSYNC
        stx PF0                 ; 3
        jmp .next

; The same delay for frames without bands (EEPROM transfers).
a26_os_delay SUBROUTINE
        ldx #5
.pad    dex
        bne .pad
        rts

; Missile positions are always in the output block; without missiles they
; are read and dropped.
a26_skip_missiles SUBROUTINE
        ldx #6
.l      lda #$20
        dex
        bne .l
        rts

; Points DSWRITE at the paddle sample buffer (offset from the output block),
; so every body line can store INPT0/INPT1 with one STA.
; Both bytes are fetched before the first DSPTR write: DSPTR moves the very
; pointer DSCOMM reads from.
a26_pad_pointer SUBROUTINE
        lda #$20
        tax
        lda #$20
        stx DSPTR
        sta DSPTR
        rts

; Reads a keyboard controller on the left port: each of the 4 rows is pulled
; low in turn (bits 4-7 as outputs), then INPT0, INPT1, INPT4 give the
; columns (0 = pressed). 4 scanlines in OVERSCAN.
a26_keypad SUBROUTINE
        ldx #$F0
        stx A26_SWACNT
        ldy #0
.row    ldx .mask,y
        stx A26_SWCHA
        sta WSYNC               ; give the lines a scanline to settle
        sta WSYNC
        lda INPT0
        asl
        rol a26_key0
        rol a26_key1
        lda INPT1
        asl
        rol a26_key0
        rol a26_key1
        lda INPT4
        asl
        rol a26_key0
        rol a26_key1
        iny
        cpy #4
        bne .row
        ldx #$00
        stx A26_SWCHA
        stx A26_SWACNT
        rts
.mask   .byte $E0, $D0, $B0, $70

; Waits for the timer while copying AMPLITUDE to AUDV0, so digital speech
; keeps playing in VBLANK and OVERSCAN.
a26_wait SUBROUTINE
.loop   lda #A26_AMPL
        sta AUDV0
        lda INTIM
        bne .loop
        rts

; ----------------------------------------------------------------------------
; a26_pos_obj - positions object X (0 P0, 1 P1, 2 M0, 3 M1, 4 BL) on one line.
; A = HM value, Y = coarse (1..13). RESx ends on cycle 7 + 5 * coarse.
; The caller applies the motion with WSYNC + HMOVE.
; ----------------------------------------------------------------------------
a26_pos_obj SUBROUTINE
        sta WSYNC
        sta HMP0,x              ; 4
.loop   dey
        bne .loop               ; 3 + 5 * coarse
        sta RESP0,x             ; 7 + 5 * coarse
        rts

; Reads (coarse, HM) for M0, M1 and BL from DSCOMM and positions them.
a26_pos_missiles SUBROUTINE
        ldx #2
.next   lda #$20                ; DSCOMM: coarse
        tay
        lda #$20                ; DSCOMM: HM
        jsr a26_pos_obj
        inx
        cpx #5
        bne .next
        rts

; ----------------------------------------------------------------------------
; AtariVox / SaveKey, right joystick port:
;   bit 0 SpeakJet serial in, bit 1 SpeakJet READY, bit 2 SDA, bit 3 SCL.
; A line is pulled low by setting its SWACNT bit (SWCHA output bits stay 0)
; and released by clearing it. Fast fetch is turned off inside these
; routines so that plain "lda #n" constants can be used.
; ----------------------------------------------------------------------------

; a26_speech - sends a26_avspeech to the SpeakJet when requested and ready.
; Cost when sending: about 650 cycles (8.6 scanlines).
a26_speech SUBROUTINE
        ldx #$0F
        stx A26_SETMODE         ; fast fetch off
        lda A26_SWCHA
        and #$02
        ora a26_avstatus
        sta a26_avstatus        ; READY sampled every frame
        lda a26_avflags
        and #$01
        beq .done
        lda A26_SWCHA
        and #$02
        beq .done
        lda a26_avspeech
        jsr a26_serial_byte
        lda a26_avstatus
        ora #$04                ; A26_AVS_SENT
        sta a26_avstatus
.done   ldx #$00
        stx A26_SETMODE         ; fast fetch on
        rts

; Sends A at 19200 baud, 8N1, LSB first: 62 cycles per bit.
        ALIGN 64
a26_serial_byte SUBROUTINE
        eor #$FF                ; SWACNT bit = 1 drives the line low
        sta a26_t0
        ldx #9                  ; start bit + 8 data bits
        sec                     ; start bit: line low
.bit    lda #$FE                ; 2
        adc #$00                ; 2  carry -> bit 0
        and #$01                ; 2
        sta A26_SWACNT          ; 4  ---- bit edge
        lsr a26_t0              ; 5  next bit -> carry
        ldy #7                  ; 2
.wait   dey
        bne .wait               ; 34
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        dex                     ; 2
        bne .bit                ; 3  = 62
        ldy #$00
        sty A26_SWACNT          ; stop bit: line released
        ldy #12
.stop   dey
        bne .stop               ; hold the stop bit
        rts

; ---- I2C bit-banging (fast fetch must be off) ----
; SWACNT values: $00 SCL/SDA released, $04 SDA low, $08 SCL low,
; $0C both low.

a26_i2c_start SUBROUTINE
        lda #$08
        sta A26_SWACNT
        lda #$00
        sta A26_SWACNT
        lda #$04
        sta A26_SWACNT
        lda #$0C
        sta A26_SWACNT
        rts

a26_i2c_stop SUBROUTINE
        lda #$0C
        sta A26_SWACNT
        lda #$04
        sta A26_SWACNT
        lda #$00
        sta A26_SWACNT
        rts

; Sends A, MSB first. Returns carry set on NACK.
a26_i2c_tx SUBROUTINE
        sta a26_t0
        ldy #8
.bit    asl a26_t0
        lda #$08
        bcs .one
        lda #$0C
.one    sta A26_SWACNT          ; data with SCL low
        and #$04
        sta A26_SWACNT          ; SCL high
        ora #$08
        sta A26_SWACNT          ; SCL low
        dey
        bne .bit
        lda #$08
        sta A26_SWACNT          ; release SDA
        lda #$00
        sta A26_SWACNT          ; SCL high: slave ACK
        lda A26_SWCHA
        and #$04
        cmp #$04                ; carry = NACK
        lda #$08
        sta A26_SWACNT
        rts

; Receives a byte into A. Carry clear on entry: ACK, set: NACK (last byte).
a26_i2c_rx SUBROUTINE
        lda #$00
        rol
        sta a26_t1
        lda #$08
        sta A26_SWACNT
        ldy #8
.bit    lda #$00
        sta A26_SWACNT          ; SCL high
        lda A26_SWCHA
        and #$04
        cmp #$04
        rol a26_t0
        lda #$08
        sta A26_SWACNT          ; SCL low
        dey
        bne .bit
        lda a26_t1
        bne .nack
        lda #$0C
        sta A26_SWACNT
        lda #$04
        sta A26_SWACNT
        lda #$0C
        sta A26_SWACNT
        bne .done
.nack   lda #$00
        sta A26_SWACNT
        lda #$08
        sta A26_SWACNT
.done   lda #$08
        sta A26_SWACNT
        lda a26_t0
        rts

; Sends START, device $A0 and the 16-bit address. Carry set on NACK.
a26_ee_address SUBROUTINE
        jsr a26_i2c_start
        lda #$A0
        jsr a26_i2c_tx
        bcs .fail
        lda a26_eehi
        jsr a26_i2c_tx
        bcs .fail
        lda a26_eelo
        jsr a26_i2c_tx
.fail   rts

; a26_eeprom - runs the transfer requested in a26_avflags.
; Write: a26_eelen bytes from a26_avbuf (one 64-byte page at most).
; Read: a26_eelen bytes into a26_avbuf.
a26_eeprom SUBROUTINE
        ldx #$0F
        stx A26_SETMODE
        lda a26_avstatus
        and #$02
        ora #$80                ; A26_AVS_EE_DONE
        sta a26_avstatus
        jsr a26_ee_address
        bcs .nodev
        lda a26_avflags
        and #$20
        beq .read
        ldx #0
.wr     lda a26_avbuf,x
        stx a26_h
        jsr a26_i2c_tx
        ldx a26_h
        inx
        cpx a26_eelen
        bne .wr
        jmp .ok
.read   jsr a26_i2c_start
        lda #$A1
        jsr a26_i2c_tx
        bcs .nodev
        ldx #0
.rd     stx a26_h
        inx
        cpx a26_eelen
        lda #$00
        rol                     ; carry set on the last byte
        lsr
        jsr a26_i2c_rx
        ldx a26_h
        sta a26_avbuf,x
        inx
        cpx a26_eelen
        bne .rd
.ok     lda a26_avstatus
        ora #$01                ; A26_AVS_ACK
        sta a26_avstatus
.nodev  jsr a26_i2c_stop
        lda #$00
        sta A26_SWACNT
        ldx #$00
        stx A26_SETMODE
        rts
