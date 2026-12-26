; What there's no time to do in C: multiplying, a row of the road, and sending the rows to the screen.
; (llvm-mos's calling convention: A, X, then __rc2 on. __rc2 to __rc19 are ours to use.)

.zeropage s1, s2, n1, n2, rv, rw, rsv, rsw, rphase, rn

; ---- mul: int32_t mul(int16_t a, uint16_t b) -----------------------------------------------------------
; By quarter squares: x * y = f(x + y) - f(x - y), where f(n) = n * n / 4.

.section .bss.mul,"aw",@nobits
.p2align 8
.globl sqr_lo, sqr_hi, nsq_lo, nsq_hi
sqr_lo: .zero 512                ; f(n)
sqr_hi: .zero 512
nsq_lo: .zero 512                ; f(n - 255): for x - y, as x + (255 - y)
nsq_hi: .zero 512

.section .zp.bss.core,"aw",@nobits
s1: .zero 2                      ; pointers into the four tables, whose low byte is one factor
s2: .zero 2
n1: .zero 2
n2: .zero 2
.globl rv, rw, rsv, rsw, rphase, rn
rv: .zero 3                      ; the road's middle at a row, 16.8 pixels
rw: .zero 2                      ; half its width, 8.8
rsv: .zero 3                     ; and what they change by, a row. The width gets less
rsw: .zero 2
rphase: .zero 1
rn: .zero 1

.section .text.mul_init,"ax",@progbits
.globl mul_init
mul_init:                        ; the pointers' high bytes
    lda #>sqr_lo
    sta s1+1
    lda #>sqr_hi
    sta s2+1
    lda #>nsq_lo
    sta n1+1
    lda #>nsq_hi
    sta n2+1
    rts


.section .text.mul,"ax",@progbits
.globl mul
.globl mulu
mul:                             ; a in A, X; b in __rc2, __rc3
    cpx #0
    bpl mulu
    ; negative: make it positive, and the answer negative after
    clc
    eor #$ff
    adc #1
    pha
    txa
    eor #$ff
    adc #0
    tax
    pla
    jsr mulu
    sta __rc4
    stx __rc5
    sec
    lda #0
    sbc __rc4
    pha
    lda #0
    sbc __rc5
    tax
    lda #0
    sbc __rc2
    sta __rc2
    lda #0
    sbc __rc3
    sta __rc3
    pla
    rts

mulu:                            ; uint32_t mulu(uint16_t a, uint16_t b)
    stx __rc7                    ; a's high byte
    ; b's bytes to Y in turn; a's low byte is set up first
    sta s1
    sta s2
    eor #$ff
    sta n1
    sta n2
    ldy __rc2                    ; low x low
    sec
    lda (s1),y
    sbc (n1),y
    sta __rc4
    lda (s2),y
    sbc (n2),y
    sta __rc5
    ldy __rc3                    ; low x high
    sec
    lda (s1),y
    sbc (n1),y
    tax
    lda (s2),y
    sbc (n2),y
    sta __rc6
    txa
    clc
    adc __rc5
    sta __rc5
    bcc 1f
    inc __rc6
1:  lda __rc7
    beq .Lshort
    sta s1
    sta s2
    eor #$ff
    sta n1
    sta n2
    ldy __rc2                    ; high x low
    sec
    lda (s1),y
    sbc (n1),y
    tax
    lda (s2),y
    sbc (n2),y
    tay
    txa
    clc
    adc __rc5
    sta __rc5
    tya
    adc __rc6
    sta __rc6
    lda #0
    adc #0
    sta __rc7
    ldy __rc3                    ; high x high
    sec
    lda (s1),y
    sbc (n1),y
    tax
    lda (s2),y
    sbc (n2),y
    tay
    txa
    clc
    adc __rc6
    sta __rc2
    tya
    adc __rc7
    sta __rc3
    lda __rc4
    ldx __rc5
    rts
.Lshort:
    lda __rc6
    sta __rc2
    lda #0
    sta __rc3
    lda __rc4
    ldx __rc5
    rts

; ---- rows: void rows(uint8_t first): rn lines of the road, from there up ---------------------------------

.section .text.rows,"ax",@progbits
.globl rows
rows:
    tay
.Lrow:
    ldx rw+1
    lda w_img,x                  ; which picture,
    sta line_img,y
    sec                          ; where: the picture's middle is the road's
    lda rv+1
    sbc w_mid_lo,x
    sta line_xl,y
    lda rv+2
    sbc w_mid_hi,x
    sta line_xh,y
    lda w_dist,x                 ; light or dark: by the distance, and ours
    clc
    adc rphase
    and #$20
    beq 1f
    lda #8
1:  ora w_fade,x                 ; and how much haze
    sta line_pal,y
    clc
    lda rv
    adc rsv
    sta rv
    lda rv+1
    adc rsv+1
    sta rv+1
    lda rv+2
    adc rsv+2
    sta rv+2
    sec
    lda rw
    sbc rsw
    sta rw
    lda rw+1
    sbc rsw+1
    sta rw+1
    iny
    dec rn
    bne .Lrow
    rts

; ---- send_lines: void send_lines(uint8_t n): the lines' pictures, widths, places and palettes -------------
; A field at a time, 14 bytes apart. RW0 and RW1 take two each

RW0 = $FFE4
STEP0 = $FFE5
ADDR0 = $FFE6
RW1 = $FFE8
STEP1 = $FFE9
ADDR1 = $FFEA

.macro FIELDS k
    lda line_field+4*\k
    sta ADDR0
    lda line_field+4*\k+1
    sta ADDR0+1
    lda line_field+4*\k+2
    sta ADDR1
    lda line_field+4*\k+3
    sta ADDR1+1
    ldy #0
.endm

.section .text.send_lines,"ax",@progbits
.globl send_lines
send_lines:
    sta __rc2
    lda #14
    sta STEP0
    sta STEP1
    FIELDS 0
1:  ldx line_img,y
    lda img_at_lo,x
    sta RW0
    lda img_at_hi,x
    sta RW1
    iny
    cpy __rc2
    bne 1b
    FIELDS 1
1:  ldx line_img,y
    lda img_w_lo,x
    sta RW0
    lda img_w_hi,x
    sta RW1
    iny
    cpy __rc2
    bne 1b
    FIELDS 2
1:  lda line_xl,y
    sta RW0
    lda line_xh,y
    sta RW1
    iny
    cpy __rc2
    bne 1b
    FIELDS 3
1:  lda line_pal,y
    sta RW0
    lda pal_page
    sta RW1
    iny
    cpy __rc2
    bne 1b
    lda #1
    sta STEP0
    sta STEP1
    rts
