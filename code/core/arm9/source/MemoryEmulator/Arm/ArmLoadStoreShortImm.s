.section ".itcm", "ax"
.altmacro

#include "AsmMacros.inc"

#ifndef GBAR3_TEST // The test ROM uses synthetic memory handlers and never installs this path.
// Bypass operand-table decoding only for the primary Game Pak window.
// Keep normal ROM cache misses, signed writeback to user R12 and abort return.
arm_func memu_armMixerFetch
    ldr lr, [r11, #-8]
    // A data abort means the condition already passed. Match only the
    // AL and PL forms of ldrsb r12, [r3, #1]! used by this mixer.
    ldr r12, =0xE1F3C0D1
    eor r12, r12, lr
    cmp r12, #0
    cmpne r12, #0xB0000000
    bne armDispatchContinue
    add r9, r3, #1
    mov r12, r9, lsr #25
    cmp r12, #4
    bne armDispatchContinue
    mov r8, r9
    mov r3, r9
    ldr lr, =memu_armLdrsbR12
    b memu_load8Rom
#endif

arm_func memu_armLoadStoreShortImm0_0
    and r10, r10, lr, lsr #10 // r10 = Rd << 2
    and r8, lr, #0xF00
    sub r9, r9, r8, lsr #4 // u=0 -> negate offset
    mov pc, r12, lsr #16

arm_func memu_armLoadStoreShortImm_0
    and r10, r10, lr, lsr #10 // r10 = Rd << 2
    mov r9, r9, lsr #2
    and r8, lr, #0xF00
    orr r9, r9, r8, lsr #4
    rsb r9, r9, #0 // u=0 -> negate offset
    mov pc, r12, lsr #16

arm_func memu_armLoadStoreShortImm0_1
    and r10, r10, lr, lsr #10 // r10 = Rd << 2
    and r8, lr, #0xF00
    mov r9, r8, lsr #4
    mov pc, r12, lsr #16

arm_func memu_armLoadStoreShortImm_1
    and r10, r10, lr, lsr #10 // r10 = Rd << 2
    mov r9, r9, lsr #2
    and r8, lr, #0xF00
    orr r9, r9, r8, lsr #4
    mov pc, r12, lsr #16

.section ".dtcm", "aw"

.balign 64

.global memu_armLoadStoreShortImmTable_0
memu_armLoadStoreShortImmTable_0:
    .word memu_armLoadStoreShortImm0_0
    .rept 15
        .word memu_armLoadStoreShortImm_0
    .endr

 .global memu_armLoadStoreShortImmTable_1
memu_armLoadStoreShortImmTable_1:
    .word memu_armLoadStoreShortImm0_1
    .rept 15
        .word memu_armLoadStoreShortImm_1
    .endr

.end
