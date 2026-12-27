.section ".itcm", "ax"

#include "AsmMacros.inc"
#include "VirtualMachine/VMDtcmDefs.inc"
#include "SdCache/SdCacheDefs.h"

memu_loadRom_base:

#define DTCM(x) (memu_loadRom_base - 0x390 + (x))

arm_func memu_load32Rom
    ldr r11, DTCM(memu_adjustedRomBlockToCacheBlockAddress)
    bic r12, r8, #(3 << (SDC_BLOCK_SHIFT - 2))
arm_func memu_load32RomContinue
    ldr r11, [r11, r12, lsr #(SDC_BLOCK_SHIFT - 2)]
    mov r9, r8, lsl #(32 - SDC_BLOCK_SHIFT)
    cmp r11, #0
        ldrne r9, [r11, r9, lsr #(32 - SDC_BLOCK_SHIFT)]
memu_romHit32:
        bxne lr
    b memu_load32RomCacheMiss

arm_func memu_load16Rom
    ldr r11, DTCM(memu_adjustedRomBlockToCacheBlockAddress)
    mov r12, r8, lsr #SDC_BLOCK_SHIFT
arm_func memu_load16RomContinue
    ldr r11, [r11, r12, lsl #2]
    bic r9, r8, r12, lsl #SDC_BLOCK_SHIFT
    cmn r11, r8, lsl #31
        ldrgth r9, [r11, r9]
memu_romHit16:
        bxgt lr

    cmp r11, #0
    ldrneh r9, [r11, r9]
    beq memu_load16RomCacheMiss
    mov r9, r9, ror #8
memu_romHit16Odd:
    bx lr

arm_func memu_load8Rom
    ldr r11, DTCM(memu_adjustedRomBlockToCacheBlockAddress)
    bic r12, r8, #(3 << (SDC_BLOCK_SHIFT - 2))
arm_func memu_load8RomContinue
    ldr r11, [r11, r12, lsr #(SDC_BLOCK_SHIFT - 2)]
    mov r9, r8, lsl #(32 - SDC_BLOCK_SHIFT)
    cmp r11, #0
        ldrneb r9, [r11, r9, lsr #(32 - SDC_BLOCK_SHIFT)]
memu_romHit8:
        bxne lr
    b memu_load8RomCacheMiss

#if defined(GBAR3_BLOCKDS) && !defined(GBAR3_TEST)
// The six BX returns keep their original conditions when CLOCK is enabled.
.pushsection .rodata.romHit, "a"
.balign 4
.global memu_romHitReturns
memu_romHitReturns:
    .word memu_romHit8, memu_romHit16, memu_romHit16Odd, memu_romHit32
    .word memu_romHit16Hi, memu_romHit16HiOdd
.popsection

// The 0x390..0x3ff handlers have no spare space. r11 is the current
// backing page, r9 already holds the result. Only r11 and r12 are scratch.
.pushsection .itcm.romHit, "ax"
arm_func memu_markRomHit
    ldr r12, =sdc_cache
    sub r11, r11, r12
    cmp r11, #SDC_SIZE
    ldrlo r12, =sdc_recent
    addlo r12, r12, r11, lsr #(SDC_BLOCK_SHIFT - 1)
    movlo r11, #1
    strloh r11, [r12]
    bx lr
.ltorg
.popsection
#endif
