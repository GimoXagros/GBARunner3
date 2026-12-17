.section ".itcm", "ax"
.altmacro

#include "AsmMacros.inc"
#include "VMDtcmDefs.inc"
#include "VMUndefinedInstructions.inc"

vm_irq_base:

#define DTCM(x) (vm_irq_base - 0xDC + (x))

/// @brief Main irq handler that handles both emulation irqs and passed
///        through irqs to the VM. Should be branched to directly from
///        the hardware irq vector.
/// @param lr The return address + 4.
arm_func vm_irq
    str r4, DTCM(vm_irqSavedR4)
    // here emulator irq tasks can be performed

    mov r13, #0x04000000
    ldr r4, [r13, #0x214]
    str lr, DTCM(vm_irqSavedLR)
    str r4, [r13, #0x214]

    tst r4, #2 // HBLANK IRQ
        bne emu_hblankIrq
arm_func emu_hblankIrqReturn
    tst r4, #(1 << 16) // ARM7 IRQ
        bne emu_arm7Irq
arm_func emu_arm7IrqReturn
    tst r4, #1 // VBLANK IRQ
        bne emu_vblankIrq
arm_func emu_vblankIrqReturn

    ldr r13, DTCM(vm_hwIrqMask)
    ldr lr, DTCM(vm_emulatedIfImeIe)
    and r13, r13, r4 // bits to add to the emulated IF
    orr r13, lr, r13
    str r13, DTCM(vm_emulatedIfImeIe)

    ldr r4, DTCM(vm_irqSavedR4)
    // 0EEE EEEE EEEE EEE0 M0FF FFFF FFFF FFFF (E = IE, M = IME, F = IF)
    //M0FFF FFFF FFFF FFF0
    tst r13, r13, lsl #17 // IF & IE
    ldr lr, DTCM(vm_irqSavedLR)
    ldr r13, DTCM(vm_cpsr)
.global vm_irqReturnForNestedIrq
vm_irqReturnForNestedIrq:
    sublss pc, lr, #4 // IME = 0 or (IF & IE == 0)

    teq r13, r13, lsl #25 // C = I flag, N = F flag
    subcss pc, lr, #4 // vm doesn't want irqs; nothing changed; resume where we left off

#ifndef GBAR3_TEST
    b .LcheckScanline
.LsaveStatus:
#else
    mrs r4, spsr
#endif
    bic r4, r4, #0xCF
    orr r4, r4, r13
    ldr sp, DTCM(vm_regs_irq) // sp_irq
    str r4, DTCM(vm_spsr_irq)

    stmfd sp!, {r0-r3,r12,lr}
    ldr r1, DTCM(vm_returnFromIrqAddress)
    str sp, DTCM(vm_regs_irq)
    str r1, DTCM(vm_regs_irq + 4)

    // only forced irqs stay on in DS REG_IE
    // if this is not done we can get in a loop of short
    // timer irqs for example
    ldr r1, DTCM(vm_forcedIrqMask)
    mov r0, #0x04000000
    strb r0, DTCM(memu_biosOpcodeId) // store MEMU_BIOS_OPCODE_ID_IRQ_ENTRY
    str r1, [r0, #0x210]

    mov lr, #0x92
    orrmi lr, lr, #0x40
    str lr, DTCM(vm_cpsr)

    and r1, r4, #0xF
    ldr r4, [r0, #-4] // load irq handler address

    mov lr, #(vm_regs_irq + 3)
    add pc, pc, r1, lsl #5
    nop
old_mode_usr:
    stmdb lr, {r13,lr}^
    b jumpToIrqHandlerWithLdmiaLr
    nop
    nop
    nop
    nop
    nop
    nop
old_mode_fiq:
    add r1, lr, #(vm_regs_sys - vm_regs_irq)
    stmdb r1, {r8,r9,r10,r11,r12,r13,lr}^
    nop
    ldmia r1, {r8,r9,r10,r11,r12}^
    b jumpToIrqHandlerWithLdmiaLr
    nop
    nop
    nop
old_mode_irq:
    ldmib lr, {lr}^
    msr spsr, #0x10 // user mode, irqs stay on, arm mode
    b vm_jumpToIrqHandler
    nop
    nop
    nop
    nop
    nop
old_mode_svc:
    add lr, lr, #(vm_regs_svc - vm_regs_irq)
    stmia lr, {r13,lr}^
    msr spsr, #0x10 // user mode, irqs stay on, arm mode
    ldmdb lr, {r13,lr}^
    b vm_jumpToIrqHandler
    nop
    nop
    nop
old_mode_4:
#ifndef GBAR3_TEST
    // Modes 0x14..0x16 are reserved. Keep the fixed ITCM table and all
    // valid mode entry points at their original offsets.
.LcheckScanline:
    ldr r4, DTCM(vm_emulatedIfImeIe)
    and r4, r4, r4, lsr #17
    bic r4, r4, #1                  // helper checks co-pending VBlank
    cmp r4, #2                      // HBlank, no other IRQ except VBlank
    bne .LguestDispatch
    ldr r4, irq_scanlineSlot
    cmp r4, #0
    beq .LguestDispatch
#else
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
#endif
old_mode_5:
#ifndef GBAR3_TEST
    ldr r4, [r4]
    cmp r4, #0                      // empty wrapper still acknowledges HBlank
    ldrne sp, irq_scanlineCallback
    cmpne r4, sp
    ldrne sp, irq_scanlineAlternate
    cmpne r4, sp
#ifdef GBAR3_BLOCKDS
    beq irq_emptyScanline
#else
    ldreq pc, .LscanlineAddress
#endif
.LguestDispatch:
    ldr sp, DTCM(vm_cpsr)
old_mode_6:
    teq r13, r13, lsl #25           // restore guest F flag for orrmi below
    mrs r4, spsr
    b .LsaveStatus
.global irq_scanlineSlot
irq_scanlineSlot:
    .word 0
.global irq_scanlineCallback
irq_scanlineCallback:
    .word 0
.LscanlineAddress:
    .word .Lscanline
.global irq_scanlineAlternate
irq_scanlineAlternate:
    .word 0
#ifdef GBAR3_BLOCKDS
.LbiosFlags:   .word 0x03007FF8
#else
    .space 4
#endif
#else
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
old_mode_6:
    nop
    nop
    nop
    nop
    nop
    nop
    nop
    nop
#endif
old_mode_abt:
    add r1, lr, #(vm_regs_abt - vm_regs_irq)
    stmia r1, {r13,lr}^
    b jumpToIrqHandlerWithLdmiaLr
    nop
    nop
    nop
    nop
    nop
old_mode_8:
#if defined(GBAR3_BLOCKDS) && !defined(GBAR3_TEST)
    // Reserved mode entries 8..10 and 12..14. Keep live callbacks on
    // the C++ path. Empty wrappers still check the live dispatcher and
    // vector, but need neither a stack frame nor a VCOUNT read.
    // Only IRQ SP and saved guest r4 are scratch. Preserve LR throughout.
.global irq_emptyScanline
irq_emptyScanline:
    cmp r4, #0
    ldrne pc, .LscanlineAddress
    ldr r4, irq_scanlineSlot
    ldr sp, .LaceSlot
    cmp r4, sp
    beq .LemptyAce
    ldr sp, .LcitySlot
    cmp r4, sp
    subne sp, sp, #4              // Seaglass slot
    cmpne r4, sp
    bne .LguestDispatch
    add r4, r4, #0x460
    add r4, r4, #12               // handler = slot + 0x46c
    ldr sp, .LbiosFlags
    ldr sp, [sp, #4]
    cmp sp, r4
    bne .LguestDispatch
    ldr sp, [sp, #-0x30]
    ldr r4, .LcityWrapper
    b .LcheckWrapper
.LcitySlot:    .word 0x030014C8
.LaceSlot:     .word 0x03003100
.LcityWrapper: .word 0x080009DD
.LaceWrapper:  .word 0x080007DD
    .org old_mode_8 + 3*32
#else
    .rept 24
    nop
    .endr
#endif
old_mode_und:
    add r1, lr, #(vm_regs_und - vm_regs_irq)
    stmia r1, {r13,lr}^
    b jumpToIrqHandlerWithLdmiaLr
    nop
    nop
    nop
    nop
    nop
old_mode_12:
#if defined(GBAR3_BLOCKDS) && !defined(GBAR3_TEST)
.LemptyAce:
    ldr sp, .LbiosFlags
    ldr sp, [sp, #4]
    add r4, r4, #0x480
    cmp sp, r4
    bne .LguestDispatch
    ldr sp, [sp, #-0x34]
    ldr r4, .LaceWrapper
.LcheckWrapper:
    cmp sp, r4
    bne .LguestDispatch
    ldr sp, .LbiosFlags
    ldrh r4, [sp]
    orr r4, r4, #2
    strh r4, [sp]
    ldr sp, irq_scanlineSlot
    ldrh r4, [sp, #12]
    orr r4, r4, #2
    strh r4, [sp, #12]
    ldr r4, DTCM(vm_emulatedIfImeIe)
    bic r4, r4, #2
    str r4, DTCM(vm_emulatedIfImeIe)
    tst r4, r4, lsl #17           // only enabled VBlank can remain
    bne .LguestDispatch
    ldr r4, DTCM(vm_irqSavedR4)
    subs pc, lr, #4
    .org old_mode_12 + 3*32
#else
    .rept 24
    nop
    .endr
#endif
old_mode_sys:
    stmdb lr, {r13,lr}^
jumpToIrqHandlerWithLdmiaLr:
    msr spsr, #0x10 // user mode, irqs stay on, arm mode
    ldmia lr, {r13,lr}^

arm_func vm_jumpToIrqHandler
// this part is only needed when jit is on
// when modifying keep jit_disable in mind
    mov r0, r4
#ifndef GBAR3_TEST
    bl jit_ensureBlockJitted
#endif

arm_func vm_jumpToIrqHandlerCommon
    mov r0, #0x04000000 // not strictly necessary when jit is off, but safety for ldmia^
    mov lr, r4
    ldr r4, DTCM(vm_irqSavedR4)
    movs pc, lr

#ifndef GBAR3_TEST
.ltorg
.section ".ewram.scanline", "ax"
.Lscanline:
    ldr sp, =dtcmIrqStackEnd
    bic sp, sp, #7
    push {r0-r3,r12,lr}
    mov r0, r4
    bl irq_tryScanline
    cmp r0, #0
    pop {r0-r3,r12,lr}
    ldreq pc, =.LguestDispatch
    ldr r4, =vm_irqSavedR4
    ldr r4, [r4]
    subs pc, lr, #4
#endif
