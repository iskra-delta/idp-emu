; FORMULA for the Partner G. Build with python3 track.py and Pasmo.
; All screen updates go through the SCN2674. Reset to exit.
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
        ld a,44h              ; 16 MHz, eight dots, fixed UDG stretch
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
; Runs of identical character and attribute pairs keep the lap in low RAM.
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
; Split 1 marks row 17. At most five early runs follow, one per row.
        ld a,45h
        out (39h),a
split:  call status
        and 4
        jr z,split
        call patches
; Split 2 marks row 23. Rows 24..35 each transfer six bytes of the
; next field's table, behind the displayed rows and before retrace.
split2: call status
        and 1
        jr z,split2
        ld de,0
        call cursor
        ld a,4
        out (35h),a
        ld c,6
block:  call lookup
        push hl
        ex de,hl
        call six
        call six
        pop hl
        dec c
        jr nz,block
; The next falling RESTRICT edge is at row zero of the next field.
        call patches
        ld de,finish
        or a
        sbc hl,de
        jr z,lap
        add hl,de
        jr frame

six:    ld b,6
        call edge
row:    ld a,(hl)
        inc hl
        call send
        djnz row
        ret

; A tagged pointer joins one extra short run to this burst. Preload
; the first run's destination before waiting for the safe interval.
patches:
        call lookup
        ld a,d
        or e
        ret z
        ld c,d
        res 7,d
        push hl
        ex de,hl
        call lookup
        call edge
write:  call cursor
        ld b,(hl)
        inc hl
run:    call cell
        djnz run
        pop hl
        bit 7,c
        jr z,patches
        res 7,c
        call lookup
        push hl
        ex de,hl
        call lookup
        jr write

edge:   in a,(36h)
        and 10h
        jr z,edge
lowbit: in a,(36h)
        and 10h
        jr nz,lowbit
        ret

lookup: ld e,(hl)
        inc hl
        ld d,(hl)
        inc hl
        ret
cursor: ld a,e
        out (3ch),a
        ld a,d
        out (3dh),a
        ret
cell:   ld a,(hl)
        out (34h),a
        inc hl
        ld a,(hl)
        out (35h),a
        inc hl
        jr commit
send:   out (34h),a
commit: ld a,0abh
        out (39h),a
ready:  in a,(39h)
        and 20h
        jr z,ready
        ret
retrace:
        call edge
        ld a,50h
        out (39h),a
waitvb: call status
        and 10h
        jr z,waitvb
        ret
status: call edge
        in a,(39h)
        ret
registers:
        db 0b8h,33h,8eh,04h,0a3h,57h,07h,0e7h
        db 0,30h,0,0,17,23,0
        defs font-$,0
        incbin "road.bin"
        if $ != finish
        .error Road data and layout are out of sync
        endif
