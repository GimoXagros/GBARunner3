#include "AsmMacros.inc"

// The halfword dispatch tables can only represent addresses in ITCM.
.section ".itcm", "ax"
.macro busEntry name
    arm_func memu_\name
        ldr pc, =.L\name
.endm
busEntry load8FlashBus
busEntry load16FlashBus
busEntry load32FlashBus
#ifndef GBAR3_BLOCKDS
busEntry store8FlashBus
#endif
busEntry store16FlashBus
busEntry store32FlashBus
.ltorg

.section ".ewram.bss", "aw", %nobits
.balign 8
.global flashBusStackBase
flashBusStackBase:
    .space 2048
.global flashBusStackEnd
flashBusStackEnd:

.section ".ewram", "ax"
.arm
.align 2
// Refill/eviction can enter FatFs. The VM's banked scratch stack is too
// small for that call chain. Mask IRQs before borrowing a private stack.
.macro enterBus
    mrs r12, cpsr
    orr r11, r12, #0x80
    msr cpsr_c, r11
    mov r11, sp
    ldr sp, =flashBusStackEnd
    push {r0-r3,r10-r12,lr}
.endm
.macro leaveBus
    mov sp, r11
    msr cpsr_c, r12
    bx lr
.endm

// Compare the selected bank and low 16 address bits with the single 4 KiB
// sector held in gSaveData. r11 initially points to flashBus.
.macro checkCachedSector miss
    ldrb r12, [r11, #2]        // bank
    mov r11, r8, lsl #16
    mov r12, r12, lsl #4
    orr r12, r12, r11, lsr #28
    ldr r11, =sFlashSector
    ldr r11, [r11]
    cmp r11, r12
    bne \miss
.endm

// The cart returns the selected byte on all bus lanes.
.macro expandReadResult
    cmp r10, #1
    beq .Lexpanded\@
    orr r9, r9, r9, lsl #8
    cmp r10, #4
    orreq r9, r9, r9, lsl #16
    beq .Lexpanded\@
    tst r8, #1
    movne r9, r9, ror #8
.Lexpanded\@:
.endm

.Lload8FlashBus:
    mov r10, #1
    b .Lread
.Lload16FlashBus:
    mov r10, #2
    b .Lread
.Lload32FlashBus:
    mov r10, #4
.Lread:
    mrs r11, cpsr
    tst r11, #0x80
    beq .LslowRead
    ldr r11, =flashBus
    ldrb r12, [r11, #1]        // reads in identification mode return the chip ID
    cmp r12, #0
    bne .LslowRead
    checkCachedSector .LslowRead
    mov r12, r8, lsl #20
    ldr r11, =gSaveData
    ldrb r9, [r11, r12, lsr #20]
    expandReadResult
    bx lr

.LslowRead:
    enterBus
    mov r0, r8
    bl flash_busRead8
    and r9, r0, #255
    pop {r0-r3,r10-r12,lr}
    expandReadResult
    leaveBus

.Lstore32FlashBus:
    and r10, r8, #3
    mov r10, r10, lsl #3
    mov r9, r9, lsr r10
#ifdef GBAR3_BLOCKDS
    ldr pc, =memu_store8FlashBus
#else
    b .Lstore8FlashBus
#endif
.Lstore16FlashBus:
    tst r8, #1
    movne r9, r9, lsr #8
#ifdef GBAR3_BLOCKDS
    ldr pc, =memu_store8FlashBus
.ltorg

// Three command writes precede every programmed byte. Keep the common
// masked-IRQ sequence in ITCM. Compare only address bits 0..15 and the
// selected byte, including on mirrored and wider accesses.
.section ".itcm", "ax"
arm_func memu_store8FlashBus
    mrs r10, cpsr
    tst r10, #0x80
    ldreq pc, =.LslowStore
    ldr r10, =flashBus
    ldrb r11, [r10]
    cmp r11, #3
    ldreq pc, =.LprogramByte
    ldrhi pc, =.LslowStore
    cmp r11, #2
    bne .LcheckKey
    ldrb r12, [r10, #1]        // identification mode
    cmp r12, #0
    ldrne pc, =.LslowStore
.LcheckKey:
    adr r12, .Lkeys
    ldr r12, [r12, r11, lsl #2]
    and r10, r9, #255
    orr r10, r10, r8, lsl #16
    cmp r10, r12
    ldrne pc, =.LslowStore
    ldr r10, =flashBus
    add r11, r11, #1
    strb r11, [r10]
    bx lr
.Lkeys:
    .word 0x555500AA, 0x2AAA0055, 0x555500A0
.ltorg
.section ".ewram", "ax"
#else
.Lstore8FlashBus:
    // In ordinary abort dispatch IRQs are already masked. The canonical
    // unlock writes only advance the command phase; they cannot access FatFs.
    mrs r10, cpsr
    tst r10, #0x80
    beq .LslowStore
    ldr r10, =flashBus
    ldrb r11, [r10]
    cmp r11, #3
    beq .LprogramByte
    cmp r11, #2
    beq .LprogramCommand
    bhi .LslowStore
    adr r12, .LunlockKeys
    ldr r12, [r12, r11, lsl #2]
    mov r10, r8, lsl #16
    cmp r10, r12, lsl #16
    bne .LslowStore
    eor r12, r9, r12, lsr #16
    tst r12, #255
    bne .LslowStore
    ldr r10, =flashBus
    add r11, r11, #1
    strb r11, [r10]
    bx lr
.LunlockKeys:
    .word 0x00AA5555, 0x00552AAA

.LprogramCommand:
    // The common AA/55/A0 sequence enters byte-program mode.
    ldrb r11, [r10, #1]
    cmp r11, #0
    bne .LslowStore
    ldr r12, =0x00A05555
    mov r11, r8, lsl #16
    cmp r11, r12, lsl #16
    bne .LslowStore
    eor r12, r9, r12, lsr #16
    tst r12, #255
    bne .LslowStore
    mov r11, #3
    strb r11, [r10]
    bx lr

#endif
.LprogramByte:
    mov r11, r10
    checkCachedSector .LslowStore
    // The first modification to a disk block schedules the normal checkpoint.
    // Once scheduled, an additional program only clears bits in that block.
    and r11, r8, #0xe00
    mov r11, r11, lsr #9
    ldr r12, =sFlashSectorDirty
    ldrb r12, [r12]
    mov r12, r12, lsr r11
    tst r12, #1
    beq .LslowStore
    mov r12, r8, lsl #20
    ldr r11, =gSaveData
    add r11, r11, r12, lsr #20
    ldrb r12, [r11]
    and r12, r12, r9
    strb r12, [r11]
    mov r11, #0
    strb r11, [r10]
    bx lr

.LslowStore:
    enterBus
    and r1, r9, #255
    mov r0, r8
    bl flash_busWrite8
    pop {r0-r3,r10-r12,lr}
    leaveBus
.ltorg
