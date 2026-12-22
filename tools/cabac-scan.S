/* Allegrex EABI leaf scans for H.264, CABAC_BITS=16, unchecked reader.
 * $4 coder, $5 max_coeff-2 (8x8: last base), $6 sig base, $7 output cursor,
 * $8 last delta (8x8: sig offsets), $9 packed table, $10 last offsets.
 * $11 low, $12 range, $13 scan position, $14 context, $15 bin, $1 input.
 * Only the initial output pointer lives on the stack. */
    .text
    .set push
    .set noreorder
    .set noat

    .macro decision cold, resume
    lbu   $15, 0($14)
    sll   $24, $12, 3
    ins   $24, $15, 2, 7
    addu  $24, $24, $9
    lw    $2, -2048($24)
    andi  $15, $15, 1
    srl   $25, $2, 24
    subu  $12, $12, $25
    sll   $24, $12, 17
    sltu  $3, $24, $11
    subu  $24, $11, $24
    movn  $12, $25, $3
    movn  $11, $24, $3
    clz   $24, $12
    srl   $25, $2, 8
    addiu $24, $24, -23
    movn  $2, $25, $3
    sllv  $11, $11, $24
    sllv  $12, $12, $24
    andi  $25, $11, 65535
    xor   $15, $15, $3
    beqz  $25, \cold
    sb    $2, 0($14)
\resume:
    .endm

    /* Refill has no effect on range. Keep the byte loads valid for either
     * alignment, with the same padding contract as FFmpeg refill2. */
    .macro refill cold, resume
\cold:
    subu  $24, $0, $11
    lbu   $2, 0($1)
    and   $24, $24, $11
    lbu   $3, 1($1)
    clz   $24, $24
    sll   $2, $2, 9
    sll   $3, $3, 1
    addu  $2, $2, $3
    ori   $25, $0, 65535
    subu  $2, $2, $25
    addiu $25, $0, 15
    subu  $24, $25, $24
    sllv  $2, $2, $24
    addiu $1, $1, 2
    b     \resume
    addu  $11, $11, $2
    .endm

    .macro scan name, wide
    .p2align 5
    .globl \name
    .ent \name
\name:
    addiu $sp, $sp, -8
    lw    $11, 0($4)
    lw    $12, 4($4)
    lw    $1, 12($4)
    sw    $7, 0($sp)
    move  $13, $0
.Lloop\@:
    .if \wide
    lbu   $14, 0($8)
    addiu $8, $8, 1
    addu  $14, $14, $6
    .else
    addu  $14, $6, $13
    .endif
    decision .Lsigfill\@, .Lsigdone\@
    .if \wide
    beqz  $15, .Lnext\@
    addu  $24, $10, $13
    lbu   $14, 0($24)
    sw    $13, 0($7)
    addu  $14, $5, $14
    .else
    beqz  $15, .Lnext\@
    addu  $14, $14, $8
    sw    $13, 0($7)
    .endif
    decision .Llastfill\@, .Llastdone\@
    bnez  $15, .Ldone\@
    addiu $7, $7, 4
.Lnext\@:
    .if \wide
    sltiu $24, $13, 62
    bnez  $24, .Lloop\@
    .else
    bne   $13, $5, .Lloop\@
    .endif
    addiu $13, $13, 1
    sw    $13, 0($7)
    addiu $7, $7, 4
.Ldone\@:
    lw    $2, 0($sp)
    sw    $11, 0($4)
    sw    $12, 4($4)
    sw    $1, 12($4)
    subu  $2, $7, $2
    srl   $2, $2, 2
    jr    $ra
    addiu $sp, $sp, 8
    refill .Lsigfill\@, .Lsigdone\@
    refill .Llastfill\@, .Llastdone\@
    .end \name
    .endm

    scan ff_psp_sig_scan, 0
    scan ff_psp_sig_scan8, 1
    .set pop
