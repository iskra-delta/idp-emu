; Four parallax waves on the Partner G. Reset to exit.
; python3 tiles.py
; pasmo --bin waves.asm WAVES.COM

stripSize equ   8*(132+15)
blankRow  equ   0040h
waveBase  equ   0100h
        org     0100h
        di
        ld      sp,0c000h
        ld      a,7
        out     (31h),a
        out     (33h),a
        ld      a,0fh
        out     (31h),a
        out     (33h),a
        ld      a,18h
        out     (30h),a
        ld      a,0c4h          ; 24 MHz, 8 dots, ROM stretch off
        out     (32h),a
        ld      a,7
        out     (21h),a         ; Blank EF9367
        xor     a
        out     (39h),a
        out     (39h),a
        ld      a,10h
        out     (39h),a
        ld      hl,registers
        ld      bc,0f38h
        otir
        ld      a,blankRow
        out     (3ah),a
        xor     a
        out     (3bh),a
        out     (3eh),a         ; Row table at 0000h
        out     (3fh),a

; Upload the font once, followed by two copies of the scrolling strips.
        ld      de,2000h
        call    cursor
        ld      hl,font
        ld      de,strips-font
        ld      c,0
        call    upload
        ld      de,waveBase
        call    cursor
        ld      hl,strips
        ld      de,stripSize
        ld      c,14h
        call    upload
        ld      hl,strips
        ld      de,stripSize
        ld      c,04h
        call    upload

; The 22 unused rows all point to one blank UDG strip.
        ld      de,blankRow
        call    cursor
        ld      b,132
clear:  xor     a
        call    write
        djnz    clear
        ld      de,0
        call    cursor
        ld      b,26
table:  ld      a,blankRow
        call    write
        xor     a
        call    write
        djnz    table
        call    update
        ld      a,2dh
        out     (39h),a

; Acknowledge the latched vertical blank, then wait for the next one.
frame:  ld      a,50h
        out     (39h),a
waitvb: in      a,(39h)
        and     10h
        jr      z,waitvb
        ld      hl,phases
        ld      b,4
        ld      c,1
move:   ld      a,(hl)
        add     a,c
        and     7fh
        ld      (hl),a
        inc     hl
        inc     c
        djnz    move
        call    update
        jr      frame

; Change only the four little-endian row pointers during retrace.
update: ld      de,11*2
        call    cursor
        ld      c,04h
        ld      a,(phases)
        call    bright
        ld      a,(phases+1)
        call    normal
        ld      a,(phases+2)
        call    bright
        ld      a,(phases+3)
normal: call    lookup
        ld      de,stripSize
        add     hl,de
        jr      send
bright: call    lookup
send:   ld      a,l
        call    write
        ld      a,h
        jp      write

lookup: add     a,a
        ld      e,a
        ld      d,0
        ld      hl,addresses
        add     hl,de
        ld      e,(hl)
        inc     hl
        ld      d,(hl)
        ex      de,hl
        ret

cursor: ld      a,e
        out     (3ch),a
        ld      a,d
        out     (3dh),a
        ret

upload: ld      a,(hl)
        inc     hl
        call    write
        dec     de
        ld      a,d
        or      e
        jr      nz,upload
        ret

write:  out     (34h),a
        ld      a,c
        out     (35h),a
        ld      a,0abh
        out     (39h),a
ready:  in      a,(39h)
        and     20h
        jr      z,ready
        ret

registers:
        db      0d0h,3eh,0bfh,05h,99h,83h,0bh,0eah
        db      00h,30h,00h,00h,00h,00h,00h
phases: db      0,16,32,48
font:   incbin  "tiles.bin"
addresses equ   $-256
strips  equ     addresses-stripSize
        if strips-font > 2048
        .error Too many UDGs
        endif
        if waveBase+2*stripSize > 4096
        .error Too many screen cells
        endif
