.section ".itcm", "ax"
.altmacro

#include "AsmMacros.inc"

arm_func patch_swiHandler
    cmp r13, #0xA0
        blo sav_swiHandler
    sub r13, r13, #(0xA0 + 1)
    ldr pc, [pc, r13, lsl #2]

.global patch_swiTable
patch_swiTable:
    .space 32 * 4

#ifdef GBAR3_BLOCKDS
.syntax unified
.section ".ewram", "ax"
// Publish only after the guest mixer returns. A skipped mix cannot rearm
// an old slot. r0 is dead at this site, r1 replaces the original literal.
arm_func patch_mixerPublish
    ldr sp, =0x02200780
    cmp lr, sp
    movsne pc, lr
    ldr sp, =dma_mixerSlots
    ldr r0, [sp]
    cmp r0, #1
    blo 1f
    cmp r0, #3
    movls r1, #6
    strls r1, [sp, r0, lsl #2]
    orrls r0, r0, #0x100
    strls r0, [sp]
1:
    ldr r1, =0x03003578
    movs pc, lr

// Select by completed mixes, not by VCount ticks that can arrive during
// a mix. r7 is overwritten by the next guest instruction. sp_svc is scratch.
arm_func patch_mixerSlot
    ldr sp, =0x023dc074
    cmp lr, sp
    movsne pc, lr
    ldr sp, =0x0203e300
    cmp r0, sp
    bne 2f
    ldr r4, [r0]
    ldr sp, =0x68736d54
    cmp r4, sp
    ldrbeq r4, [r0, #11]
    cmpeq r4, #3
    ldreq r4, [r0, #16]
    cmpeq r4, #448
    bne 2f
    ldrb r4, [r0, #4]
    sub r7, r4, #1
    cmp r7, #2
    bhi 2f
    ldr sp, =dma_mixerSlots
    ldr r7, [sp]
    cmp r7, #0x100
    subhi r7, r7, #255
    subs r4, r7, #1
    cmp r4, #2
    movhi r7, #1
    str r7, [sp]
    mov r4, #0
    str r4, [sp, r7, lsl #2]
    // Guest countdown 1,3,2 selects byte offsets 0,448,896.
    cmp r7, #1
    moveq r4, #1
    rsbne r4, r7, #5
    movs pc, lr
2:
    ldr sp, =dma_mixerSlots
    mov r7, #0
    str r7, [sp]
    str r7, [sp, #4]
    str r7, [sp, #8]
    str r7, [sp, #12]
    ldrb r4, [r0, #4]
    movs pc, lr

// A byte-only SoundMode update holds the mixer lock for a single reverb
// store. Publish that byte atomically instead of losing a whole VBlank mix.
arm_func patch_soundModeByte
    ldr sp, =0x023dd650
    cmp lr, sp
    movsne pc, lr
    ldr sp, =0x0203e300
    cmp r5, sp
    ldreq sp, =0x68736d54
    cmpeq r0, sp
    moveq sp, r3, lsr #7
    cmpeq sp, #1
    ldrbeq sp, [r5, #11]
    cmpeq sp, #3
    ldreq sp, [r5, #16]
    cmpeq sp, #448
    strne r0, [r5]
    movsne pc, lr
    and r4, r3, #127
    strb r4, [r5, #5]
    mov r0, r1
    mrs r4, spsr
    bic r4, r4, #0xf0000000
    orr r4, r4, #0x60000000
    msr spsr_f, r4
    add lr, lr, #0x72
    movs pc, lr
.ltorg

// Copied ahead of three immutable 0x140-byte loops in the executable
// mirror. Only stack-staged samples use them. Keep the original fault
// address for direct ROM reads and the scratch-buffer fallback.
.balign 4
.global patch_mixerDispatch
patch_mixerDispatch:
    mov r2, r3, lsr #24
    cmp r2, #3
    bne 1f
    ldr r2, 2f
    cmp r0, r2
    blo 5f
    beq 5f + 0x140
    b 5f + 0x280
1:
    ldr r2, 3f
    ldr r2, [r2]
    ldr pc, 4f
2:  .word 0x03006384 // middle template
3:  .word 0x03006368 // last template emitted in IWRAM
4:  .word 0x030061D0 // resume after the displaced ldr
    .space 64 - (. - patch_mixerDispatch)
5:
#endif

.end