; Tutankhamun for the Iskra Delta Partner G. Reset to exit.
; Build with pasmo --bin tut.asm TUT.COM
; See README.md for attribution and picture format.

screen  equ     0040h
cells   equ     112*36
lines   equ     8
        if screen + cells > 1000h
        .error Text exceeds the Partner G display RAM
        endif

        org     0100h
        di
        ld      sp,0c000h

; Disable PIO interrupts and set both ports to output.
        ld      a,7
        out     (31h),a
        out     (33h),a
        ld      a,0fh
        out     (31h),a
        out     (33h),a
        ld      a,18h
        out     (30h),a
        ld      a,0c4h
        out     (32h),a
        ld      a,7             ; Blank EF9367 graphics
        out     (21h),a

; Reset the SCN2674 and keep the display off during the transfer.
        xor     a
        out     (39h),a
        out     (39h),a
        ld      a,10h
        out     (39h),a
        ld      hl,registers
        ld      bc,0f38h        ; 15 initialization bytes to port 38h
        otir
        ld      a,low screen
        out     (3ah),a         ; SSR1 = 0040h
        xor     a
        out     (3bh),a
        out     (3eh),a         ; SSR2 = 0000h
        out     (3fh),a

; Eight visible scan lines in each 16-byte character slot.
        ld      hl,picture
        ld      de,2000h
        ld      c,128
glyph:  call    cursor
        ld      b,lines
line:   ld      a,(hl)
        inc     hl
        out     (34h),a
        xor     a
        call    write
        djnz    line
        ld      a,e
        add     a,16
        ld      e,a
        jr      nc,next
        inc     d
next:   dec     c
        jr      nz,glyph

; Each cell supplies its own UDG code and attribute.
        ld      de,screen
        call    cursor
        ld      de,cells
cell:   ld      a,(hl)
        inc     hl
        out     (34h),a
        ld      a,(hl)
        inc     hl
        call    write
        dec     de
        ld      a,d
        or      e
        jr      nz,cell
        ld      a,2dh           ; Enable text
        out     (39h),a
done:   halt
        jr      done

cursor: ld      a,e
        out     (3ch),a
        ld      a,d
        out     (3dh),a
        ret

write:  out     (35h),a
        ld      a,0abh          ; Write at cursor and advance
        out     (39h),a
ready:  in      a,(39h)
        and     20h
        jr      z,ready
        ret

registers:
        db      38h,2ah,67h,04h,0a3h,6fh,07h,0e7h
        db      00h,30h,00h,00h,00h,00h,00h
        db      "Cropped and dithered from Golden mask of Tutankhamun by Thomas Clouet",13,10
        db      "https://commons.wikimedia.org/wiki/File:Golden_mask_of_Tutankhamun.jpg",13,10
        db      "CC BY-SA 4.0 https://creativecommons.org/licenses/by-sa/4.0/",0
picture:
        incbin  "tut.pic"
        if $ - picture != 128*lines + 2*cells
        .error Picture size does not match the display geometry
        endif
