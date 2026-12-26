.section ".itcm", "ax"
.arm

#include "AsmMacros.inc"
#include "VirtualMachine/VMDtcmDefs.inc"

arm_dispatch_base:

#define DTCM(x) #(arm_dispatch_base - 0x400 + x)

arm_func memu_armDispatch
    str lr, DTCM(memu_inst_addr)
    msr cpsr_c, #0x91 // switch to fiq mode
    ldr r11, DTCM(memu_inst_addr)
    ldr r8, DTCM(memu_arm_table_addr)

#ifdef GBAR3_HICODE_CACHE_MAPPING
    subs r12, r11, #0x08000000
        bhs readInstructionFromCache
#endif

.global memu_armFetch
memu_armFetch:
    ldr lr, [r11, #-8] // lr = instruction

.global armDispatchContinue
armDispatchContinue:
    movs r10, #(0xF << 2) // also clears Z flag
    and r12, lr, #0x0FF00000
    mov r9, lr, lsl #25
    add r11, r8, r9, lsr #30
    ldrb r12, [r11, r12, lsr #18]!
    ldrb r8, [r11, #0x500]
    // Rn
    and r9, r10, lr, lsr #14
    ldr r12, [r9, -r12, lsl #6] // r12 = Rn handler address
    // Rm
    and r9, r10, lr, lsl #2 // r9 = Rm << 2
    ldr r8, [r9, -r8, lsl #6] // r8 = Rm handler address
    // Rd
    ldrb r11, [r11, #0x280]
    bx r8

#ifdef GBAR3_HICODE_CACHE_MAPPING

readInstructionFromCache:
    sub r12, r12, #8
    mcr p15, 3, r12, c15, c0, 0 // set index
    mrc p15, 3, lr, c15, c3, 0 // read data
    b armDispatchContinue

#endif

#if defined(GBAR3_BLOCKDS) && !defined(GBAR3_TEST)
arm_func memu_stageMixer
    ldr pc, =memu_copyMixer
    .ltorg
#endif

#ifndef GBAR3_TEST // The test ROM uses synthetic memory handlers and never installs this path.
.section ".text.mixerFetch", "ax"
// Select the extra operand check at boot, before entering the VM. Leave
// the ordinary fetch untouched for all other ROMs.
arm_func memu_enableMixerFetch
    ldr r0, =memu_armFetch
    ldr r1, =memu_armMixerFetch
    sub r1, r1, r0
    sub r1, r1, #8
    mov r1, r1, lsr #2
    orr r1, r1, #0xEA000000
    str r1, [r0]
    bx lr
#endif

.end
