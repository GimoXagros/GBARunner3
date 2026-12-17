.section ".itcm", "ax"
.altmacro

#include "AsmMacros.inc"
#include "ArmMacros.inc"
#include "SdCache/SdCacheDefs.h"

#ifndef GBAR3_TEST // The test ROM uses synthetic memory handlers and never installs this path.
// Bypass operand-table decoding only for the primary Game Pak window.
// Keep normal ROM cache misses, signed writeback to user R12 and abort return.
arm_func memu_armMixerFetch
    ldr lr, [r11, #-8]
    // A data abort means the condition already passed. Match only the
    // AL and PL forms of ldrsb r12, [r3, #1]! used by this mixer.
    ldr r12, =0xE1F3C0D1
#ifdef GBAR3_BLOCKDS
    eors r12, r12, lr
#else
    eor r12, r12, lr
    cmp r12, #0
#endif
    cmpne r12, #0xB0000000
    bne armDispatchContinue
    add r9, r3, #1
    mov r12, r9, lsr #25
    cmp r12, #4
    bne armDispatchContinue
#ifdef GBAR3_BLOCKDS
    mov r3, r9
    // Resolve the live page every time. A miss still takes the normal
    // cache path and its signed load continuation, with r8 = guest address.
    ldr r11, =(sdc_romBlockToCacheBlock - (0x08000000 >> (SDC_BLOCK_SHIFT - 2)))
    mov r10, r9, lsr #SDC_BLOCK_SHIFT
    ldr r11, [r11, r10, lsl #2]
    bic r10, r9, r10, lsl #SDC_BLOCK_SHIFT
    cmp r11, #0
    beq .LmixerMiss
    ldrsb r9, [r11, r10]
    str r9, [sp, #-4]
    ldmdb sp, {r12}^
    memu_armReturn
.LmixerMiss:
    mov r8, r9
#else
    mov r8, r9
    mov r3, r9
#endif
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
