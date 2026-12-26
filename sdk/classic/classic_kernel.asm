; codesize: 1000
; classic_kernel.asm - the picture and the sound of VCS Studio Classic, for
; cartridges without an ARM: 4K, 8K (F8), 16K (F6) and 32K (F4), with or
; without Superchip.
;
; a26 puts it in the last bank, together with the drawings and the sounds
; (build/classic_data.asm). C code calls it through classic.h.
;
; Visible part, 200 lines in NTSC and PAL:
;   24 lines   score of six digits, then the two players are placed
;   176 lines  arena: 88 pairs of lines, 22 playfield rows of 4 pairs
;
; Longest lines of the arena, counting every page crossing:
;   first of a pair    75 of 76 cycles (pair 1, reads the next row)
;   second of a pair   75 of 76 cycles (pair 3, closes the loop)
; Nothing else fits there: extra work belongs in VBLANK or OVERSCAN.
;
; (c) 2026 JCV Games
; SPDX-License-Identifier: GPL-3.0-or-later

;@defs          A line like this one says what follows: names and macros (defs),
;               what is repeated in every bank with drawings (art), or what is
;               only in the last bank (main). See "drawings in several banks" in
;               docs/architecture.md.
CL_PAIRS   = 88
CL_ROWS    = 22
CL_NLANES  = 7                  ; lanes of player 1, 12 pairs each
        IFCONST CL_WIDE
CL_PF_BYTES = CL_ROWS*4
        ELSE
CL_PF_BYTES = CL_ROWS*2
        ENDIF

; Work area (cl_t, 27 bytes of zero page). The score uses the first 12 bytes
; from the end of a frame to the next picture; the rest is free for the calls.
cl_dig     = cl_t               ; pointers to the six digits
cl_cnt     = cl_t+12
cl_tmp     = cl_t+13
cl_ptr     = cl_t+14
cl_gfx0    = cl_t               ; pointers to the drawing and the colors
cl_col0    = cl_t+2
cl_gfx1    = cl_t+4
cl_col1    = cl_t+6
cl_pf1p    = cl_t+8             ; playfield row n is at pointer + n + 1
cl_pf2p    = cl_t+10
cl_pfcp    = cl_t+12
cl_n1      = cl_t+14            ; PF1, PF2 and color of the next row
cl_n2      = cl_t+15
cl_n3      = cl_t+16
cl_h0      = cl_t+17            ; height - 1
cl_h1      = cl_t+18
cl_d0      = cl_t+19            ; pairs left until the bottom of each object
cl_d1      = cl_t+20
cl_dm0     = cl_t+21
cl_dm1     = cl_t+22
cl_dbl     = cl_t+23
cl_row     = cl_t+24
cl_ys      = cl_t+25
cl_n4      = cl_t+26            ; PF0 of the next row

        IFCONST CL_LANES
cl_lane    = cl_t+18            ; lane being drawn, 0 at the top
cl_turns   = cl_t+20            ; turns of the loop that places its player
CL_TURN_AT = $9E                ; from cl_idle_top to .turn
        ENDIF

        IFCONST CL_WIDE
cl_gx0     = cl_t               ; drawings (the color is one for each player)
cl_gx1     = cl_t+2
cl_l1p     = cl_t+4             ; left PF1 and PF2: row n is at pointer + n
cl_l2p     = cl_t+6
cl_r1p     = cl_t+8             ; right PF1 and PF2: at pointer + n + 1
cl_r2p     = cl_t+10
; cl_pfcp                       ; as in the other kernels: n3, h0, h1, d0, d1,
;                               ; dm0, dbl, row, ys, n4
cl_l1      = cl_t+14            ; the row on the screen
cl_l2      = cl_t+15
cl_r1      = cl_t+22
cl_r2      = cl_t+27
cl_m1      = cl_t+28            ; right half of the next row
cl_m2      = cl_t+29
CL_LAST_AT = $1D8                ; from cl_idle_top to .last
        ENDIF

;@main
; ----------------------------------------------------------------------------
; cl_sync - end of OVERSCAN, VSYNC and start of VBLANK. Reads the buttons.
cl_sync SUBROUTINE
cl_idle_os                      ; a26 check measures the time spent here
.wait   lda INTIM
        bmi .late               ; the game took too long: go on at once
        bne .wait
.late   lda #2
        sta WSYNC
        sta VSYNC
        inc frame_count
        lda INPT4               ; buttons: bit 7 low = pressed
        and #$80
        lsr
        sta cl_tmp
        lda INPT5
        and #$80
        ora cl_tmp              ; b7 player 1, b6 player 0
        eor #$C0
        IFCONST CL_PADDLES
        sta cl_tmp              ; and the buttons of the paddles, which are the
        lda SWCHA               ; right and left of the joystick
        eor #$FF
        and #$C0
        asl
        bcc .nopad
        ora #$40
.nopad  ora cl_tmp
        ENDIF
        sta WSYNC
        tax
        eor cl_fire             ; changed since the last frame...
        stx cl_fire
        and cl_fire             ; ...and pressed now
        sta cl_new
        jsr cl_rnd              ; a new random number in every frame
        sta WSYNC
        lda #0
        sta WSYNC
        sta VSYNC
        lda #CL_VBLANK_TIM
        sta TIM64T
        rts

; ----------------------------------------------------------------------------
; cl_rnd - next random number (1 to 255) in A
cl_rnd SUBROUTINE
        lda cl_rand
        lsr
        bcc .no
        eor #$B4
.no     bne .ok
        lda #$A5                ; also starts the sequence at power-up
.ok     sta cl_rand
        rts

;@art
; ----------------------------------------------------------------------------
; cl_place - object X (0-4: P0 P1 M0 M1 BL) at pixel A, 0 to 159. Takes one
; or two lines; the fine part waits for the next HMOVE.
        IF (. & $FF) > $E0
        ALIGN 256
        ENDIF
cl_place SUBROUTINE
        cpx #2
        adc #0                  ; players show one pixel later than the rest
        sec
        sta WSYNC
.div    sbc #15
        bcs .div
        eor #7
        asl
        asl
        asl
        asl
        sta.w HMP0,x
        sta RESP0,x
        rts

; ----------------------------------------------------------------------------
; cl_sprite - drawing, colors, size and direction of player X; Y = X * 4
cl_sprite SUBROUTINE
        stx cl_ys
        lda obj_size,x
        sta NUSIZ0,x
        lda obj_flip,x
        sta REFP0,x
        lda sprite_id,x
        tax
        lda cl_spr_h,x
        ldx cl_ys
        sta cl_h0,x
        dec cl_h0,x
        clc
        adc obj_y,x
        sta cl_d0,x
        sec
        sbc #CL_PAIRS           ; pointer = table + y + height - 88
        sta cl_n1
        lda #0
        sbc #0
        sta cl_n2
        lda sprite_id,x
        tax
        clc
        lda cl_n1
        adc cl_spr_gl,x
        sta.wy cl_gfx0,y
        lda cl_n2
        adc cl_spr_gh,x
        sta.wy cl_gfx0+1,y
        clc
        lda cl_n1
        adc cl_spr_cl,x
        sta.wy cl_col0,y
        lda cl_n2
        adc cl_spr_ch,x
        sta.wy cl_col0+1,y
        ldx cl_ys
        rts

        IFCONST CL_WIDE
; ----------------------------------------------------------------------------
; cl_wsprite - the same for the wide playfield: no table of colors
cl_wsprite SUBROUTINE
        stx cl_ys
        lda obj_size,x
        sta NUSIZ0,x
        lda obj_flip,x
        sta REFP0,x
        ldy sprite_id,x
        lda cl_spr_h,y
        sta cl_h0,x
        dec cl_h0,x
        clc
        adc obj_y,x
        sta cl_d0,x
        sec
        sbc #CL_PAIRS
        sta cl_n1
        lda #0
        sbc #0
        sta cl_n2
        txa
        asl
        tax
        clc
        lda cl_n1
        adc cl_spr_gl,y
        sta cl_gx0,x
        lda cl_n2
        adc cl_spr_gh,y
        sta cl_gx0+1,x
        ldx cl_ys
        rts
        ENDIF

; ----------------------------------------------------------------------------
; cl_draw - the picture, then the sound and the preparation of the next score.
; Called at the end of VBLANK; returns in OVERSCAN with the rest of it free.

;@defs
; NEXT_GFX: drawing of player \1 in A and its color in X for pair Y. 23 cycles.
        MAC CL_NEXT
        lda cl_h0+{1}           ; 3
        dcp cl_d0+{1}           ; 5
        bcs .draw{2}            ; 2 or 3
        lda #0                  ; 2
        ldx obj_color+{1}   ; 3   a missile alone keeps its own color
        jmp .done{2}            ; 3
.draw{2}
        lax (cl_col0+{1}*4),y   ; 6
        lda (cl_gfx0+{1}*4),y   ; 6
.done{2}
        ENDM

; CL_ENABLE: missile or ball {1}, 15 cycles. The carry becomes the enable bit.
; CL_PADDLE: remembers the last pair in which paddle {1} was still charging, 8
; cycles. A and X stay as they are.
        MAC CL_PADDLE
        IFCONST CL_PADDLES
        bit INPT0+{1}           ; 3
        bmi .pad{2}             ; 2 or 3
        sty pad_y+{1}           ; 3
.pad{2}
        ENDIF
        ENDM
        IFCONST CL_PADDLES
CL_PAD_EVEN = 0
CL_PAD_ODD  = CL_PADDLES-1      ; two paddles take turns
        ELSE
CL_PAD_EVEN = 0
CL_PAD_ODD  = 0
        ENDIF

        MAC CL_ENABLE
        lda obj_h+{1}           ; 3
        dcp cl_dm0+{1}          ; 5
        lda #1                  ; 2
        adc #0                  ; 2
        sta ENAM0+{1}           ; 3
        ENDM

; For the lanes: the new row, 24 cycles; reading the next one, 24, and its color
        IFCONST CL_LANES
        MAC CL_ROW
        lda cl_n4
        sta PF0
        lda cl_n3
        sta COLUPF
        lda cl_n1
        sta PF1
        lda cl_n2
        sta PF2
        ENDM
        MAC CL_READROW
        ldy cl_row
        lda (cl_pf1p),y
        sta cl_n1
        lda (cl_pf2p),y
        sta cl_n2
        ENDM
        MAC CL_READCOLOR
        ldy cl_row
        lda (cl_pfcp),y
        sta cl_n3
        lsr
        lda #0
        sbc #0
        sta cl_n4
        dec cl_row
        ENDM
        ENDIF

;@art
cl_draw SUBROUTINE
        IFCONST CL_ART          ; the digits are in the bank that draws them
        jsr cl_digits
        ENDIF
        ldx #4                  ; ball and missiles: only the arena shows them
.place  lda obj_x,x
        jsr cl_place
        dex
        cpx #1
        bne .place
        lda obj_y+2             ; where they end
        sec
        adc obj_h
        sta cl_dm0
        lda obj_y+3
        sec
        adc obj_h+1
        sta cl_dm1
        lda obj_y+4
        sec
        adc obj_h+2
        sta cl_dbl
cl_idle_vb
.wait   lda INTIM
        bmi .late
        bne .wait
.late
        IFCONST CL_PADDLES
        lda #CL_PAIRS-1
        sta pad_y
        IF CL_PADDLES > 1
        sta pad_y+1
        ENDIF
        ENDIF
        ldx #0
        lda #CL_TOP_TIM
        sta WSYNC
        sta HMOVE               ; still dark: nobody sees its black comb
        sta TIM64T
        sta WSYNC
        stx VBLANK              ; the picture starts here
        stx REFP0
        stx REFP1
        lda #3                  ; three close copies of each player: 6 digits
        sta NUSIZ0
        sta NUSIZ1
        sta VDELP0
        sta VDELP1
        lda score_color
        sta COLUP0
        sta COLUP1
        ldy #7
        sty cl_cnt
        jmp .score
        IF (. & $FF) > $C0
        ALIGN 256
        ENDIF
.score  sta WSYNC
        sta HMCLR
        ldx #8
.pause  dex
        bne .pause
        nop
        nop
        nop
.digits ldy cl_cnt
        lda (cl_dig),y
        sta GRP0
        sta WSYNC
        lda (cl_dig+2),y
        sta GRP1
        lda (cl_dig+4),y
        sta GRP0
        lda (cl_dig+6),y
        sta cl_tmp
        lda (cl_dig+8),y
        tax
        lda (cl_dig+10),y
        tay
        lda cl_tmp
        sta GRP1
        stx GRP0
        sty GRP1
        sta GRP0
        dec cl_cnt
        bpl .digits
        lda #0
        sta GRP0
        sta GRP1
        sta GRP0
        sta VDELP0
        sta VDELP1

        IFCONST CL_LANES
; ----------------------------------------------------------------------------
; The arena in seven lanes of 12 pairs, and 4 pairs of ground. Player 1 is
; placed again at the top of every lane, so there are seven of them, of up to
; three copies each. Player 0, missile 0 and the ball go anywhere.
;
;   pair 0      the missile; what lane it is
;   pair 1      RESP1; pointers to the drawing
;   pairs 2-11  the drawing, 10 rows, the last one at the bottom
;
; HMOVE goes in every line: the black strip that it leaves on the left is then
; the same everywhere. Missile 1 is not drawn: it follows player 1.
; Longest line: 75 of 76 (second of pair 1).
        ldx #0
        ldy #0
        jsr cl_sprite
        jsr cl_pfptr
        ldx #0
        stx cl_lane
        lda obj_x
        jsr cl_place

        jmp .top
        IF ((. + CL_TURN_AT) & $FF) > $FC
        ds 4                    ; the loop that counts turns stays in one page
        ENDIF
cl_idle_top
.top    lda INTIM
        bne .top
        sta WSYNC
        sta HMOVE
        ldy #CL_ROWS
        lda (cl_pf1p),y         ; first row
        sta cl_n1
        lda (cl_pf2p),y
        sta cl_n2
        lda (cl_pfcp),y
        sta cl_n3
        lsr
        lda #0
        sbc #0
        sta cl_n4
        dey
        sty cl_row
        ldy #CL_PAIRS-1
        sty cl_ys
        sta CXCLR
        sta HMCLR
        sta WSYNC
        sta HMOVE
        CL_NEXT 0,a

.lane
CL_K    SET 0
        REPEAT 12
CL_R    SET CL_K & 3
        ; ---- first line
        sta WSYNC
        sta HMOVE               ; 3
        sta GRP0                ; 6
        stx COLUP0              ; 9
        IF CL_R == 0
        CL_ROW                  ; +24: a new row of playfield
        ENDIF
        IF CL_K == 0
        dec cl_dm0              ; +20: this pair and the next one
        CL_ENABLE 0
        CL_PADDLE CL_PAD_EVEN,a
        ENDIF
        IF CL_K == 1
        ldy cl_turns            ; 12
        nop                     ; 14
.turn   dey
        bne .turn
        sta RESP1               ; 16 + 5 * turns, 71 at most
        ENDIF
        IF CL_K == 2
        dec cl_dbl              ; +10: the ball did not move in two pairs
        dec cl_dbl
        ENDIF
        IF CL_K > 2
        CL_ENABLE 2             ; +15
        ENDIF
        IF CL_R == 2
        CL_READROW              ; +24
        ENDIF
        IF CL_R == 3
        CL_READCOLOR            ; +24
        ENDIF
        IF CL_K > 1
        ldy #11-CL_K            ; +17: player 1
        lax (cl_col1),y
        lda (cl_gfx1),y
        ldy cl_ys
        ENDIF
        ; ---- second line
        sta WSYNC
        sta HMOVE               ; 3
        IF CL_K == 0
        lda #0
        sta GRP1                ; 8
        ldx cl_lane
        ldy lane_x,x            ; 15
        lda cl_postab,y         ; 19
        sta HMP1
        and #$0F
        sta cl_turns            ; 27
        lda lane_size,x         ; copies, and bit 3: looks to the left
        sta NUSIZ1
        sta REFP1               ; 37
        ldy cl_ys
        ENDIF
        IF CL_K == 1
        ldx cl_lane
        ldy lane_id,x           ; 10
        lda cl_spr_gl,y
        sta cl_gfx1
        lda cl_spr_gh,y
        sta cl_gfx1+1
        lda cl_spr_cl,y
        sta cl_col1
        lda cl_spr_ch,y
        sta cl_col1+1           ; 38
        sta HMCLR               ; 41
        ldy cl_ys
        ENDIF
        IF CL_K > 1
        sta GRP1                ; 6
        stx COLUP1              ; 9
        CL_ENABLE 0             ; 24
        ENDIF
        IF CL_K == 2
        CL_ENABLE 2             ; 39
        ENDIF
        dey
        sty cl_ys               ; +5
        IF CL_K > 2 && CL_R != 1 && CL_K != 11
        CL_PADDLE CL_PAD_EVEN,b ; +8
        ENDIF
        IF CL_K > 2 && CL_R == 1
        CL_PADDLE CL_PAD_ODD,c
        ENDIF
        IF CL_K == 11
        inc cl_lane             ; +12
        lda cl_lane
        cmp #CL_NLANES
        beq .ground
        ENDIF
        CL_NEXT 0,c             ; +23
CL_K    SET CL_K + 1
        REPEND
        jmp .lane

.ground CL_NEXT 0,d
CL_K    SET 0
        REPEAT 4
        sta WSYNC
        sta HMOVE
        sta GRP0
        stx COLUP0
        IF CL_K == 0
        CL_ROW
        ENDIF
        CL_ENABLE 2
        sta WSYNC
        sta HMOVE
        IF CL_K == 0
        lda #0
        sta GRP1
        ENDIF
        CL_ENABLE 0
        dey
        IF CL_K < 3
        CL_PADDLE CL_PAD_ODD,d
        CL_NEXT 0,e
        ENDIF
CL_K    SET CL_K + 1
        REPEND
        ENDIF                   ; CL_LANES

        IFCONST CL_WIDE
; ----------------------------------------------------------------------------
; The arena with 32 columns of playfield, the right half different from the
; left one. PF1 and PF2 are written twice in every line, the second time just
; when the beam goes through the middle: PF2 has to change in cycle 48, not
; before and not after. Everything up to there takes the same time always;
; what does not (the next drawing) goes at the end.
;
; In every line: 15 cycles of left half, a gap of 27 for something else, 12 of
; right half, 18 to prepare a player. The gaps of the 8 lines of a row:
;   0  right half of the new row    4  reads the right half of the next one
;   1  missile 0                    5  missile 0
;   2  color of the next row        6  ball
;   3  ball                         7  left half of the next row
; So the shots are drawn every two pairs, each player has one color, and there
; is no missile 1.

; Right half, 12 cycles, and the drawing of player {1} for pair Y, up to 18
        MAC CL_RIGHT
        lda cl_r2               ; 45
        sta PF2                 ; 48
        lda cl_r1
        sta PF1                 ; 54
        lda cl_h0+{1}
        dcp cl_d0+{1}
        bcs .draw{2}
        lda #0
        jmp .done{2}
.draw{2}
        lda (cl_gx0+{1}*2),y
.done{2}
        sta WSYNC
        ENDM

; Left half after GRP{1}, 15 cycles
        MAC CL_LEFT
        sta GRP{1}              ; 3
        lda cl_l1
        sta PF1                 ; 9
        lda cl_l2
        sta PF2                 ; 15
        ENDM

        ldx #0
        jsr cl_wsprite
        ldx #1
        jsr cl_wsprite
        jsr cl_pfptr
        ldx #0
        lda obj_x
        jsr cl_place
        inx
        lda obj_x+1
        jsr cl_place

        jmp .top
        IF ((. + CL_LAST_AT) & $FF) < $5C
        ds $5C-((. + CL_LAST_AT) & $FF) ; the branch to .last stays in its page
        ENDIF
cl_idle_top
.top    lda INTIM
        bne .top
        sta WSYNC
        sta HMOVE
        ldy #CL_ROWS-1          ; first row
        lda (cl_l1p),y
        sta cl_l1
        lda (cl_l2p),y
        sta cl_l2
        iny
        lda (cl_r1p),y
        sta cl_m1
        lda (cl_r2p),y
        sta cl_m2
        lda (cl_pfcp),y
        sta cl_n3
        dey
        sty cl_row
        ldy #CL_PAIRS-1
        sty cl_ys
        lsr
        lda #0                  ; 73 at most
        sta WSYNC
        sbc #0
        sta cl_n4
        sta HMCLR
        sta CXCLR
        lda obj_color
        sta COLUP0
        lda obj_color+1
        sta COLUP1
        lda cl_h0
        dcp cl_d0
        bcs .first
        lda #0
        jmp .firstd
.first  lda (cl_gx0),y
.firstd sta WSYNC

.row    jmp .row0               ; 3  the first time it takes the same as the rest
.row0   sta GRP0                ; 6
        lda cl_n3
        sta COLUPF              ; 12
        lda cl_n4
        sta PF0                 ; 18
        lda cl_l1
        sta PF1                 ; 24
        lda cl_l2
        sta PF2                 ; 30
        lda cl_m1
        sta cl_r1
        lda cl_m2
        sta cl_r2               ; 42
        CL_RIGHT 1,a

        CL_LEFT 1
        dec cl_dm0
        CL_ENABLE 0
        dey
        sty cl_ys
        nop                     ; 42
        CL_RIGHT 0,b

        CL_LEFT 0
        ldy cl_row
        lda (cl_pfcp),y
        sta cl_n3
        lsr
        lda #0
        sbc #0                  ; bit 0 of the color = no margin
        sta cl_n4
        ldy cl_ys               ; 38
        nop
        nop                     ; 42
        CL_RIGHT 1,c

        CL_LEFT 1
        dec cl_dbl
        CL_ENABLE 2
        dey
        sty cl_ys
        nop
        CL_RIGHT 0,d

        CL_LEFT 0
        ldy cl_row
        lda (cl_r1p),y
        sta cl_m1
        lda (cl_r2p),y
        sta cl_m2
        dec cl_row
        ldy cl_ys               ; 42
        CL_RIGHT 1,e

        CL_LEFT 1
        dec cl_dm0
        CL_ENABLE 0
        dey
        sty cl_ys
        nop
        CL_RIGHT 0,f

        CL_LEFT 0
        dec cl_dbl
        CL_ENABLE 2             ; 35
        lda cl_row              ; 38
        bmi .last               ; 40
        nop                     ; 42
        CL_RIGHT 1,g

        CL_LEFT 1
        ldy cl_row
        lda (cl_l1p),y
        sta cl_l1
        lda (cl_l2p),y
        sta cl_l2
        ldy cl_ys
        dey
        sty cl_ys               ; 42
        CL_RIGHT 0,h
        jmp .row0               ; 3

.last                           ; 41
        lda.w cl_r2             ; an absolute address, one cycle more: 45
        sta PF2                 ; 48
        lda cl_r1
        sta PF1
        lda cl_h1
        dcp cl_d1
        bcs .drawi
        lda #0
        jmp .donei
.drawi  lda (cl_gx1),y
.donei  sta WSYNC
        CL_LEFT 1
        ldx #5                  ; 17
.pause2 dex
        bne .pause2             ; 41
        lda.w cl_r2             ; 45
        sta PF2                 ; 48
        lda cl_r1
        sta PF1
        ENDIF                   ; CL_WIDE

        IFNCONST CL_LANES
        IFNCONST CL_WIDE
        ldx #0                  ; the two players
        ldy #0
        jsr cl_sprite
        ldx #1
        ldy #4
        jsr cl_sprite
        jsr cl_pfptr
        ldx #0
        lda obj_x
        jsr cl_place
        inx
        lda obj_x+1
        jsr cl_place

cl_idle_top
.top    lda INTIM
        bne .top
        sta WSYNC
        sta HMOVE
        ldy #CL_ROWS
        lda (cl_pf1p),y         ; first row
        sta cl_n1
        lda (cl_pf2p),y
        sta cl_n2
        lda (cl_pfcp),y
        sta cl_n3
        lsr
        lda #0
        sbc #0
        sta cl_n4
        dey
        sty cl_row
        ldy #CL_PAIRS-1
        sta CXCLR
        sta HMCLR
        sta WSYNC
        CL_NEXT 0,a

.arena
CL_K    SET 0
        REPEAT 4
        ; ---- first line: player 0 and the ball
        sta WSYNC
        sta GRP0                ; 3
        stx COLUP0              ; 6
        IF CL_K == 0
        lda cl_n3               ; the new row, before the beam gets there
        sta COLUPF              ; 12
        lda cl_n4
        sta PF0                 ; 18
        lda cl_n1
        sta PF1                 ; 24
        lda cl_n2
        sta PF2                 ; 30
        ENDIF
        CL_ENABLE 2             ; +15
        IF CL_K == 1
        sty cl_ys               ; read the next row, 27
        ldy cl_row
        lda (cl_pf1p),y
        sta cl_n1
        lda (cl_pf2p),y
        sta cl_n2
        ldy cl_ys
        ENDIF
        IF CL_K == 2
        sty cl_ys               ; and its color, 18
        ldy cl_row
        lda (cl_pfcp),y
        sta cl_n3
        ldy cl_ys
        ENDIF
        IF CL_K == 3
        lda cl_n3               ; bit 0 of the color = no margin, 12
        lsr
        lda #0
        sbc #0
        sta cl_n4
        ENDIF
        IF CL_K == 3
        CL_PADDLE CL_PAD_ODD,a
        ENDIF
        CL_NEXT 1,b             ; +23
        ; ---- second line: player 1 and the missiles
        sta WSYNC
        sta GRP1                ; 3
        stx COLUP1              ; 6
        CL_ENABLE 0             ; 21
        CL_ENABLE 1             ; 36
        dey                     ; 38
        IF CL_K == 0 || CL_K == 2
        CL_PADDLE CL_PAD_EVEN,b ; +8
        ENDIF
        IF CL_K == 1
        CL_PADDLE CL_PAD_ODD,c
        ENDIF
        IF CL_K == 3
        dec cl_row              ; 43
        bmi .end                ; 45
        ENDIF
        CL_NEXT 0,c             ; +23
CL_K    SET CL_K + 1
        REPEND
        jmp .arena              ; 71, WSYNC ends at 74

        ENDIF
        ENDIF

.end    lda #0
        IFCONST CL_PADDLES
        ldx #$82                ; bit 7 discharges the paddles until the next picture
        ELSE
        ldx #2
        ENDIF
        sta WSYNC
        stx VBLANK
        sta PF0
        sta PF1
        sta PF2
        sta GRP0
        sta GRP1
        sta ENAM0
        sta ENAM1
        sta ENABL
        lda #CL_OVERSCAN_TIM
        sta TIM64T
        IFCONST CL_ART
        rts                     ; cl_draw_() goes to the last bank for the rest
        ELSE
        jmp cl_after
        ENDIF

; ----------------------------------------------------------------------------
; cl_pfptr - pointers to the playfield in use
cl_pfptr SUBROUTINE
        lda pf_id
        and #$7F
        tax
        lda cl_pf_cl,x          ; colors of the rows
        sta cl_pfcp
        lda cl_pf_ch,x
        sta cl_pfcp+1
        lda cl_pf_l,x           ; PF1, 22 bytes from the bottom, then PF2
        ldy cl_pf_h,x
        IFCONST CL_PF_RAM
        bit pf_id
        bpl .rom
        lda #<(pf_ram+$80)    ; the copy in the Superchip
        ldy #>(pf_ram+$80)
.rom
        ENDIF
        IFCONST CL_WIDE         ; the four tables are in the same page
        sty cl_l1p+1
        sty cl_l2p+1
        sty cl_r1p+1
        sty cl_r2p+1
        clc
        adc #1
        sta cl_l1p
        adc #CL_ROWS
        sta cl_l2p
        adc #CL_ROWS-1
        sta cl_r1p
        adc #CL_ROWS
        sta cl_r2p
        rts
        ENDIF
        sta cl_pf1p
        sty cl_pf1p+1
        clc
        adc #CL_ROWS
        sta cl_pf2p
        bcc .same
        iny
.same   sty cl_pf2p+1
        rts

; ----------------------------------------------------------------------------
; cl_digits - pointers to the digits of the score, to lives and four digits,
; or to the letters of a text
cl_digits SUBROUTINE
        IFCONST CL_TEXT
        ldx text_id
        bmi .score
        lda cl_txt_l,x
        sta cl_ptr
        lda cl_txt_h,x
        sta cl_ptr+1
        ldx #5
.letter txa
        tay
        lda (cl_ptr),y
        pha
        txa
        asl
        tay
        pla
        jsr .put
        dex
        bpl .letter
        rts
.score
        ENDIF
        ldx #2
        ldy #8
.next   lda score,x
        and #$0F
        jsr .put2
        lda score,x
        lsr
        lsr
        lsr
        lsr
        jsr .put
        dey
        dey
        dey
        dey
        dex
        bpl .next
        ldx lives
        cpx #255
        beq .full               ; 255: the six digits of the score
        cpx #254
        beq .split              ; 254: two scores, with a gap between them
        ldy #0
        txa
        and #$0F
        jsr .put
        ldy #2
        lda #10                 ; blank
        jmp .put
.split  ldy #4
        lda #10
        jsr .put
        ldy #6
        lda #10
        jmp .put
.full   rts
.put2   iny                     ; the right digit of the pair
        iny
        jsr .put
        dey
        dey
        rts
.put    sta cl_tmp              ; 8 bytes per letter
        lsr
        lsr
        lsr
        lsr
        lsr
        sta cl_cnt
        lda cl_tmp
        asl
        asl
        asl
        clc
        adc #<cl_font
        sta.wy cl_dig,y
        lda cl_cnt
        adc #>cl_font
        sta.wy cl_dig+1,y
        rts

; ----------------------------------------------------------------------------
; cl_pfpix - playfield under pixel A (0-159), pair Y (0-87)
; Returns Y = row from the bottom, X = 0 PF1 or CL_ROWS PF2, A = bit; carry
; set if it is outside of the 32 middle columns.
cl_pfpix SUBROUTINE
        IFCONST CL_WIDE
        ldx #0
        stx cl_n2
        ENDIF
        cmp #80
        bcc .left
        eor #$FF                ; the right half is the mirror of the left one
        adc #159                ; (carry set: 159 - x)
        IFCONST CL_WIDE
        ldx #CL_ROWS*2          ; or a table of its own
        stx cl_n2
        ENDIF
.left   sec
        sbc #16
        bcc .out
        lsr
        lsr
        sta cl_tmp
        tya
        lsr
        lsr
        eor #$FF
        sec
        adc #CL_ROWS-1          ; 21 - row
        cmp #CL_ROWS
        bcs .out
        tay
        lda cl_tmp
        ldx #0
        cmp #8
        bcc .pf1
        ldx #CL_ROWS
        eor #$0F                ; PF2 is drawn from bit 0 to bit 7
.pf1    stx cl_cnt
        tax
        IFCONST CL_WIDE
        lda cl_cnt
        clc
        adc cl_n2
        sta cl_cnt
        ENDIF
        lda cl_bits,x
        ldx cl_cnt
        clc
        rts
.out    sec
        rts
cl_bits .byte $80,$40,$20,$10,$08,$04,$02,$01

; cl_pfhit - A = not zero if there is playfield under pixel A, pair Y
cl_pfhit SUBROUTINE
        cmp #16
        bcc .side
        cmp #144
        bcs .side
        jsr cl_pfpix
        bcs .none
        sta cl_tmp
        stx cl_cnt
        tya
        clc
        adc cl_cnt
        sta cl_cnt
        inc cl_cnt              ; the tables are read from one byte before
        lda pf_id
        and #$7F
        tax
        lda cl_pf_l,x
        ldy cl_pf_h,x
        IFCONST CL_PF_RAM
        bit pf_id
        bpl .rom
        lda #<(pf_ram+$80)
        ldy #>(pf_ram+$80)
.rom
        ENDIF
        sta cl_ptr
        sty cl_ptr+1
        ldy cl_cnt
        lda (cl_ptr),y
        and cl_tmp
        rts
.side   tya                     ; the margin: bit 0 of the color of the row
        lsr
        lsr
        eor #$FF
        sec
        adc #CL_ROWS            ; 22 - row
        sta cl_cnt
        lda pf_id
        and #$7F
        tax
        lda cl_pf_cl,x
        sta cl_ptr
        lda cl_pf_ch,x
        sta cl_ptr+1
        ldy cl_cnt
        beq .none
        cpy #CL_ROWS+1
        bcs .none
        lda (cl_ptr),y
        and #1
        eor #1
        rts
.none   lda #0
        rts

        IFCONST CL_PF_RAM
; ----------------------------------------------------------------------------
; cl_pfcopy - playfield A to the Superchip, where the game can change it
cl_pfcopy SUBROUTINE
        tax
        ora #$80
        sta pf_id
        lda cl_pf_l,x
        sta cl_ptr
        lda cl_pf_h,x
        sta cl_ptr+1
        ldx #0
        ldy #1
.copy   lda (cl_ptr),y
        sta pf_ram+1,x
        iny
        inx
        cpx #CL_PF_BYTES
        bne .copy
        rts

; cl_pfplot - pixel A, pair Y of the Superchip playfield: cl_n3 = 0 clears it
cl_pfplot SUBROUTINE
        jsr cl_pfpix
        bcs .out
        sta cl_tmp
        tya
        clc
        adc cl_cnt
        tax
        lda cl_n3
        beq .clear
        lda pf_ram+$81,x
        ora cl_tmp
        sta pf_ram+1,x
        rts
.clear  lda cl_tmp
        eor #$FF
        and pf_ram+$81,x
        sta pf_ram+1,x
.out    rts
        ENDIF

;@main
; ----------------------------------------------------------------------------
; cl_after - what follows the picture: paddles, sound, the next score
cl_after SUBROUTINE
        IFCONST CL_PADDLES
        ldx #CL_PADDLES-1       ; half of the old value and half of the new one
.pad    lda paddle_pos,x        ; (two pixels per pair): the hand shakes less
        lsr
        clc
        adc pad_y,x
        sta paddle_pos,x
        dex
        bpl .pad
        ENDIF
        jsr cl_sound
        IFNCONST CL_ART
        jsr cl_digits
        ENDIF
        lda #CL_SCORE_X         ; the players draw the next score
        ldx #0
        jsr cl_place
        inx
        lda #CL_SCORE_X+8
        jsr cl_place
        IFCONST CL_SAVE
        lda cl_ee
        beq .nosave
        ldx INTIM               ; a frame full of notes and effects has no time:
        cpx #9                  ; the next one will do
        bcc .busy
        jmp cl_save
.nosave
        ENDIF
        IFCONST CL_AVOX
        lda INTIM
        cmp #13
        bcc .busy
        jmp cl_speech
        ENDIF
.busy
        rts

; ----------------------------------------------------------------------------
; Sound. Each voice plays an effect or, if there is none, its part of the song.
;   effect  AUDC, AUDF, AUDV of each frame; $FF ends it
;   song    frames, note (b5-b6 waveform, 0 = rest; b0-b4 AUDF); 0 ends it
cl_sound SUBROUTINE
        ldx #1
.voice  txa
        asl
        tay                     ; 2 bytes per pointer
        IFCONST CL_MUSIC
        lda song_id
        bmi .nomusic
        dec cl_mt,x
        bne .hold
        lda.wy cl_mp,y          ; next note
        sta cl_ptr
        lda.wy cl_mp+1,y
        sta cl_ptr+1
        sty cl_tmp
        ldy #0
        lda (cl_ptr),y
        bne .event
        txa                     ; end of this part: start it again, or stop
        pha
        ldx song_id
        lda cl_song_loop,x
        bne .again
        pla
        tax
        lda #$FF
        sta song_id
        ldy cl_tmp
        jmp .nomusic
.again  pla
        tax
        ldy cl_tmp
        jsr cl_part
        ldy #0
        lda (cl_ptr),y
.event  sta cl_mt,x
        iny
        lda (cl_ptr),y
        sta cl_mn,x
        ldy cl_tmp
        clc
        lda cl_ptr
        adc #2
        sta.wy cl_mp,y
        lda cl_ptr+1
        adc #0
        sta.wy cl_mp+1,y
.hold   lda cl_mn,x
        sta AUDF0,x
        lsr
        lsr
        lsr
        lsr
        lsr
        sta cl_cnt
        beq .volume             ; rest
        sty cl_tmp
        tay
        lda cl_waves,y
        sta AUDC0,x
        ldy song_id
        lda cl_mt,x             ; the note fades as it ends
        lsr
        cmp cl_song_vol,y
        bcc .fade
        lda cl_song_vol,y
.fade   ldy cl_tmp
.volume sta AUDV0,x
        jmp .effect
.nomusic
        ENDIF
        lda #0
        sta AUDV0,x
.effect lda.wy cl_sp+1,y
        beq .next
        sta cl_ptr+1
        lda.wy cl_sp,y
        sta cl_ptr
        sty cl_tmp
        ldy #0
        lda (cl_ptr),y
        cmp #$FF
        bne .play
        ldy cl_tmp
        lda #0
        sta.wy cl_sp+1,y
        beq .next
.play   sta AUDC0,x
        iny
        lda (cl_ptr),y
        sta AUDF0,x
        iny
        lda (cl_ptr),y
        sta AUDV0,x
        ldy cl_tmp
        clc
        lda cl_ptr
        adc #3
        sta.wy cl_sp,y
        lda cl_ptr+1
        adc #0
        sta.wy cl_sp+1,y
.next   dex
        bmi .out
        jmp .voice
.out    rts

; cl_effect - effect A on voice X
cl_effect SUBROUTINE
        tay
        txa
        asl
        tax
        lda cl_sfx_l,y
        sta cl_sp,x
        lda cl_sfx_h,y
        sta cl_sp+1,x
        rts

        IFCONST CL_MUSIC
; cl_music - starts song A; $FF stops the music
cl_music SUBROUTINE
        sta song_id
        tax
        bmi .out
        ldx #0
        jsr .start
        inx
.start  lda #1
        sta cl_mt,x
        txa
        asl
        tay
        jsr cl_part
        lda cl_ptr
        sta.wy cl_mp,y
        lda cl_ptr+1
        sta.wy cl_mp+1,y
.out    rts

; cl_part - cl_ptr = start of the part of voice X in the song. Keeps X and Y.
cl_part SUBROUTINE
        sty cl_cnt
        txa
        clc
        adc song_id
        adc song_id
        tay
        lda cl_song_l,y
        sta cl_ptr
        lda cl_song_h,y
        sta cl_ptr+1
        ldy cl_cnt
        rts
cl_waves .byte 0,4,12,6         ; AUDC of the three waveforms of the notes
        ENDIF

        IFCONST CL_AVOX
; ----------------------------------------------------------------------------
; cl_speech - sends one byte of the phrase to the AtariVox when it is ready
cl_speech SUBROUTINE
        lda cl_say+1
        beq .out
        lda SWCHA
        and #$02                ; READY
        beq .out
        ldy #0
        lda (cl_say),y
        cmp #$FF
        beq .end
        inc cl_say
        bne .send
        inc cl_say+1
.send   jmp cl_serial
.end    sty cl_say+1
.out    rts

; cl_phrase - starts phrase A
cl_phrase SUBROUTINE
        tax
        lda cl_phr_l,x
        sta cl_say
        lda cl_phr_h,x
        sta cl_say+1
        rts

; cl_serial - A at 19200 baud, 8N1, lowest bit first: 62 cycles per bit
        IF (. & $FF) > $C0
        ALIGN 256
        ENDIF
cl_serial SUBROUTINE
        eor #$FF                ; a bit of SWACNT at 1 drives the line low
        sta cl_tmp
        ldx #9                  ; start bit and 8 bits of data
        sec
.bit    lda #$FE                ; 2
        adc #0                  ; 2  carry -> bit 0
        and #$01                ; 2
        sta SWACNT              ; 4  ---- edge of the bit
        lsr cl_tmp              ; 5
        ldy #7                  ; 2
.wait   dey
        bne .wait               ; 34
        nop                     ; 2
        nop                     ; 2
        nop                     ; 2
        dex                     ; 2
        bne .bit                ; 3  = 62
        ldy #0
        sty SWACNT              ; stop bit: the line goes free
        ldy #12
.stop   dey
        bne .stop
        rts
        ENDIF

        IFCONST CL_SAVE
; ----------------------------------------------------------------------------
; cl_save - the best score and the EEPROM of the AtariVox or SaveKey, one byte
; per frame. cl_ee is the step: 1-6 write, 9-15 read, 0 nothing to do.
cl_save SUBROUTINE
        tax
        inc cl_ee
        lda cl_ee_val-1,x
        cpx #1
        beq .start
        cpx #9
        beq .start
        cpx #12
        beq .start
        cpx #4
        bcc .send               ; address, for writing
        cpx #13
        bcs .read
        cpx #7
        bcs .send               ; address, for reading
        lda best-4,x            ; the three bytes of the score
.send   jsr cl_i2c_tx
        bcs .none
        lda cl_ee
        cmp #7
        beq .stop
        rts
.start  pha
        jsr cl_i2c_start
        pla
        jmp .send
.read   cpx #15                 ; carry set: it is the last byte
        stx cl_cnt
        jsr cl_i2c_rx
        ldx cl_cnt
        sta best-13,x
        cpx #15
        bne .out
        lda best
        cmp #$FF                ; never written
        bne .stop
.clear  lda #0
        sta best
        sta best+1
        sta best+2
.stop   lda #0
        sta cl_ee
        lda #$0C                ; I2C stop
        sta SWACNT
        lda #$04
        sta SWACNT
        lda #$00
        sta SWACNT
.out    rts
.none   lda cl_ee               ; nobody answers: no AtariVox, no SaveKey
        cmp #9
        bcs .clear
        bcc .stop

cl_ee_val
        .byte $A0,>CL_SAVE_BASE,<CL_SAVE_BASE,0,0,0,0,0
        .byte $A0,>CL_SAVE_BASE,<CL_SAVE_BASE,$A1

; SWACNT values: $00 both lines free, $04 SDA low, $08 SCL low, $0C both low
cl_i2c_start SUBROUTINE
        lda #$08
        sta SWACNT
        lda #$00
        sta SWACNT
        lda #$04
        sta SWACNT
        lda #$0C
        sta SWACNT
        rts

; Sends A. Returns carry set if nobody answers.
cl_i2c_tx SUBROUTINE
        sta cl_tmp
        ldy #8
.bit    asl cl_tmp
        lda #$08
        bcs .one
        lda #$0C
.one    sta SWACNT              ; data with SCL low
        and #$04
        sta SWACNT              ; SCL high
        ora #$08
        sta SWACNT              ; SCL low
        dey
        bne .bit
        lda #$08
        sta SWACNT
        lda #$00
        sta SWACNT              ; SCL high: the EEPROM answers
        lda SWCHA
        and #$04
        cmp #$04
        lda #$08
        sta SWACNT
        rts

; Receives a byte in A. Carry set: it is the last one.
cl_i2c_rx SUBROUTINE
        lda #0
        rol
        sta cl_ptr
        lda #$08
        sta SWACNT
        ldy #8
.bit    lda #$00
        sta SWACNT
        lda SWCHA
        and #$04
        cmp #$04
        rol cl_tmp
        lda #$08
        sta SWACNT
        dey
        bne .bit
        lda cl_ptr
        bne .last
        lda #$0C                ; "go on"
        sta SWACNT
        lda #$04
        sta SWACNT
        lda #$0C
        sta SWACNT
        bne .done
.last   lda #$00
        sta SWACNT
.done   lda #$08
        sta SWACNT
        lda cl_tmp
        rts
        ENDIF
