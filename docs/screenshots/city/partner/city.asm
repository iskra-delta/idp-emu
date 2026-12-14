; CITY for the Partner G. Build with python3 build.py and Pasmo.
; The font is uploaded once. Reset to exit.
        include "layout.inc"
        org 0100h
        di
        ld sp,0c000h
        ld a,7
        out (31h),a
        out (33h),a
        ld a,0fh
        out (31h),a
        out (33h),a
        ld a,18h
        out (30h),a
        ld a,0c4h             ; 24 MHz, eight dots, fixed UDG stretch
        out (32h),a
        ld a,7
        out (21h),a           ; blank graphics
        xor a
        out (39h),a
        out (39h),a
        ld a,10h
        out (39h),a
        ld hl,registers
        ld bc,0f38h
        otir
        xor a
        out (3ah),a
        out (3bh),a
        out (3eh),a
        out (3fh),a

        ld de,2000h
        call cursor
        ld hl,font
        ld de,2048
        xor a
        out (35h),a
glyph:  ld a,(hl)
        inc hl
        call send
        dec de
        ld a,d
        or e
        jr nz,glyph
        call cursor
; Runs of identical character and attribute pairs keep the city in low RAM.
load:   ld b,(hl)
        inc hl
        ld a,b
        or a
        jr z,start
        ld c,(hl)
        inc hl
        ld a,(hl)
        inc hl
        out (35h),a
repeat: ld a,c
        call send
        djnz repeat
        jr load
start:  ld a,2dh
        out (39h),a
        call retrace

lap:    ld hl,lists
frame:  call retrace
; Behind the beam on the old frame. Rows 1 through 14.
        ld c,14
        call patches

; Transfer the next row table in three bursts, after the AVDC has
; fetched those entries for this field. The table starts at zero.
        ld c,3
table:  ld b,12
        call edge
        ld a,c
        cp 3
        jr nz,row
        ld de,0
        call cursor
        ld a,4
        out (35h),a
row:    ld a,(hl)
        inc hl
        call send
        djnz row
        dec c
        jr nz,table

; Now ahead of the beam on the new frame. Rows 0 through 14.
        ld c,15
        call patches
        ld de,finish
        or a
        sbc hl,de
        jr z,lap
        add hl,de
        jr frame

; Each slot spans one character row. Either wait for the next
; safe interval or send a run of interleaved character/attribute bytes.
patches:
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ld a,d
        or e
        jr nz,change
        call edge
        jr next
; Save the destination, read the run pointer and put the list
; continuation on the stack. HL then reads the run and DE sets the cursor.
change: push de
        ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ex de,hl           ; HL = run, DE = continuation
        ex (sp),hl         ; HL = destination
        ex de,hl           ; DE = destination
        ex (sp),hl         ; HL = run, stack = continuation
        ld b,(hl)
        inc hl
        call edge
        call cursor
run:    ld a,(hl)
        inc hl
        out (34h),a
        ld a,(hl)
        inc hl
        out (35h),a
        call commit
        djnz run
        pop hl
next:   dec c
        jr nz,patches
        ret

edge:   in a,(36h)
        and 10h
        jr z,edge
lowbit: in a,(36h)
        and 10h
        jr nz,lowbit
        ret

cursor: ld a,e
        out (3ch),a
        ld a,d
        out (3dh),a
        ret
send:   out (34h),a
commit: ld a,0abh
        out (39h),a
ready:  in a,(39h)
        and 20h
        jr z,ready
        ret

; Clear the vertical blank latch and sample it only on a falling
; RESTRICT edge. A new vertical blank brings us to screen row zero.
retrace:
        call edge
        ld a,50h
        out (39h),a
waitvb: call edge
        in a,(39h)
        and 10h
        jr z,waitvb
        ret

registers:
        db 0f8h,3eh,0bfh,04h,91h,83h,0fh,0efh
        db 0,30h,0,0,0,0,0
        defs font-$,0
        incbin "city.bin"
        if $ != finish
        .error City data and layout are out of sync
        endif
