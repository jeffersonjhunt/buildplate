; player.s: the play routine in each JOBnn.SID, for the sound card's 6510 (or any .sid player's). tools/mksid.py
; assembles it and puts a song's data after it.
;
; A song is the register writes tools/sidtrack.py makes, packed. The registers are in groups of neighbours, each group
; with a stream of tokens of its own. A token is a frame's writes, or some frames with none:
;
;   $00-$7F        a frame: bit n set, the group's register n gets the next byte; in the order 0 to 6
;   $80-$BF        $80+n: n+1 frames with no write
;   $FE n (r v)*n  a frame: n writes in the order given, the group's register r gets v
;
; and two that take no time:
;
;   $C0-$FD a      $C0+n: the n+1 tokens at the address a (low, high), none of them one of these two; then go on here
;   $FF a          go on at the address a: the song's loop
;
; Registers are numbered from the group's first, so voices that play alike share their tokens.
;
; MIT licence: see TRADEMARKS.md.

        .setcpu "6502"

ptr     = $FB                   ; two bytes: where the group is in its stream
count   = $FD
SID     = $D400                 ; the second SID is at $D420: a group's base reaches it
TIMER   = 17045 - 1             ; 1,022,727 Hz / 60: the timer counts one more than it is set to

        .segment "CODE"
        jmp init
        jmp play

; The song's start: every register 0, every group at its stream's beginning, 60 calls a second.
init:   lda #0
        ldx #$18
@sid:   sta SID,x
        sta SID+$20,x
        dex
        bpl @sid
        ldx #NGROUPS-1
@grp:   lda #0
        sta idle,x
        sta left,x
        lda startlo,x
        sta plo,x
        lda starthi,x
        sta phi,x
        dex
        bpl @grp
        lda #<TIMER
        sta $DC04
        lda #>TIMER
        sta $DC05
        rts

; One frame of every group. X is the group.
play:   ldx #0
group:  lda idle,x
        beq @go
        dec idle,x
        jmp next
@go:    lda plo,x
        sta ptr
        lda phi,x
        sta ptr+1
token:  ldy #0
        lda (ptr),y
        bmi other
        iny
        sta count               ; the bits still to do
        stx group_x+1
        lda base,x
        tax
        lda count
@bit:   beq group_x             ; none left
        lsr count
        bcc @no
        lda (ptr),y
        iny
        sta SID,x
@no:    inx
        lda count
        jmp @bit

; The token is done, Y bytes of it: on to the next, or back from a copy's last.
group_x: ldx #0                 ; (the group, put here)
done:   tya
        clc
        adc ptr
        sta plo,x
        lda ptr+1
        adc #0
        sta phi,x
        lda left,x
        beq next
        dec left,x
        bne next
        lda backlo,x
        sta plo,x
        lda backhi,x
        sta phi,x
next:   inx
        cpx #NGROUPS
        bne group
        rts

other:  iny
        cmp #$C0
        bcs @more
        and #$3F                ; this frame, and so many after it
        sta idle,x
        bpl done
@more:  cmp #$FE
        beq list
        bcs jump
        and #$3F                ; a copy
        sta left,x
        inc left,x
        lda ptr
        clc
        adc #3
        sta backlo,x
        lda ptr+1
        adc #0
        sta backhi,x
jump:   lda (ptr),y
        pha
        iny
        lda (ptr),y
        sta ptr+1
        pla
        sta ptr
        jmp token

list:   lda (ptr),y
        iny
        sta count
        stx group_x+1
@write: ldx group_x+1
        lda (ptr),y
        iny
        clc
        adc base,x
        tax
        lda (ptr),y
        iny
        sta SID,x
        dec count
        bne @write
        jmp group_x

plo:    .res NGROUPS            ; each group's: its place in its stream,
phi:    .res NGROUPS
idle:   .res NGROUPS            ; frames still to pass with no write,
left:   .res NGROUPS            ; tokens left of a copy, and where to go on after it
backlo: .res NGROUPS
backhi: .res NGROUPS

; mksid.py's: where each group's stream starts, its first register from $D400, and the streams.
startlo:
starthi = startlo + NGROUPS
base    = starthi + NGROUPS
