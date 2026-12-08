.section .text
.align 2

.global bridge_port_out_asm
.global bridge_port_in_asm
.global bridge_mem_read8_d7
.global bridge_mem_read16_d7
.global bridge_mem_write_d7_d6
.global bridge_mem_write16_d7_d6
.global bridge_z80_ldir
.global bridge_z80_otir

bridge_port_out_asm:
    movem.l %d1-%d5/%a0-%a6, -(%sp)
    move.l %d0, -(%sp)
    move.l %d7, -(%sp)
    jsr bridge_port_out
    addq.l #8, %sp
    movem.l (%sp)+, %d1-%d5/%a0-%a6
    rts

bridge_port_in_asm:
    movem.l %d1-%d5/%a0-%a6, -(%sp)
    move.l %d7, -(%sp)
    jsr bridge_port_in
    addq.l #4, %sp
    movem.l (%sp)+, %d1-%d5/%a0-%a6
    rts

bridge_mem_read8_d7:
    move.l %a1, -(%sp)
    cmpi.l #0x10000, %d7
    bcs.s 1f
    cmpi.l #0x00400000, %d7
    bcc.s 1f
    move.l %d7, %a1
    move.b (%a1), %d6
    move.l (%sp)+, %a1
    rts
1:  lea sms_mem, %a1
    andi.l #0x1FFF, %d7
    move.b (%a1,%d7.l), %d6
    move.l (%sp)+, %a1
    rts

bridge_mem_read16_d7:
    move.l %a1, -(%sp)
    cmpi.l #0x10000, %d7
    bcs.s 1f
    cmpi.l #0x003FFFFE, %d7
    bcc.s 1f
    move.l %d7, %a1
    move.b 1(%a1), %d6
    lsl.w #8, %d6
    move.b (%a1), %d6
    move.l (%sp)+, %a1
    rts
1:  lea sms_mem, %a1
    andi.l #0x1FFE, %d7
    move.b 1(%a1,%d7.l), %d6
    lsl.w #8, %d6
    move.b (%a1,%d7.l), %d6
    move.l (%sp)+, %a1
    rts

bridge_mem_write_d7_d6:
    move.l %a1, -(%sp)
    lea sms_mem, %a1
    andi.l #0x1FFF, %d7
    move.b %d6, (%a1,%d7.l)
    move.l (%sp)+, %a1
    rts

bridge_mem_write16_d7_d6:
    move.l %a1, -(%sp)
    lea sms_mem, %a1
    andi.l #0x1FFE, %d7
    move.b %d6, (%a1,%d7.l)
    lsr.w #8, %d6
    move.b %d6, 1(%a1,%d7.l)
    move.l (%sp)+, %a1
    rts

bridge_z80_ldir:
    andi.l #0x1FFF, %d1
    beq.s 3f
1:  move.l %d3, %d7
    jsr bridge_mem_read8_d7
    move.l %d2, %d7
    jsr bridge_mem_write_d7_d6
    addq.l #1, %d3
    addq.l #1, %d2
    subq.w #1, %d1
    bne.s 1b
3:  rts

bridge_z80_otir:
    move.w %d1, %d6
    lsr.w #8, %d6
    andi.w #0xFF, %d6
    beq.s 2f
1:  move.l %d3, %d7
    jsr bridge_mem_read8_d7
    move.b %d6, %d0
    move.b %d1, %d7
    move.w %d6, -(%sp)
    jsr bridge_port_out_asm
    move.w (%sp)+, %d6
    addq.l #1, %d3
    subq.b #1, %d6
    bne.s 1b
2:  andi.w #0x00FF, %d1
    rts
