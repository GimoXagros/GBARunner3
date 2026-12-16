#include "common.h"
#include "Scanline.h"
#include "Peripherals/RomGpio/RtcPersistence.h"
#include "MemoryEmulator/RomDefs.h"
#include "Emulator/IoRegisters.h"
#include "VirtualMachine/VMDtcm.h"

// A zero slot keeps ordinary IRQs on the ITCM path. Publish the slot last.
extern "C" volatile u32 irq_scanlineSlot;
extern "C" volatile u32 irq_scanlineCallback;

namespace
{
    template<typename T>
    inline volatile T& reg(u32 address)
    {
        return *reinterpret_cast<volatile T*>(address);
    }
}

// Match the IRQ dispatcher, HBlank wrapper and complete leaf including its
// literal pool. The same game code can identify unrelated ROM revisions.
[[gnu::section(".ewram.scanline"), gnu::noinline]]
void irq_identifyScanline(const u8* rom, u32 loadedBytes)
{
    using RtcPersistence::CalculateFnv1a;
    irq_scanlineSlot = 0;
    if (loadedBytes != ROM_LINEAR_SIZE)
        return;
    if (CalculateFnv1a(rom + 0x26C, 0x15C) == 0x0A54B370 &&
        CalculateFnv1a(rom + 0x9DC, 0x30) == 0xF0837B4C &&
        CalculateFnv1a(rom + 0x1794A4, 0x44) == 0xAE546BC6)
    {
        irq_scanlineCallback = 0x081794A5;
        irq_scanlineSlot = 0x030014C8;
    }
    else if (CalculateFnv1a(rom + 0x248, 0x15C) == 0x4D531718 &&
             CalculateFnv1a(rom + 0x7DC, 0x30) == 0x23E2DCAF &&
             CalculateFnv1a(rom + 0xD2E6C, 0x38) == 0xD60BA56F)
    {
        irq_scanlineCallback = 0x080D2E6D;
        irq_scanlineSlot = 0x03003100;
    }
}

// Called only after normal IRQ gating and priority checks. These two leaf
// callbacks split the screen at line 80 and write one scroll register.
// Preserve the wrapper's acknowledgements and the register readback shadow.
extern "C" [[gnu::section(".ewram.scanline")]] bool irq_tryScanline()
{
    // The matched city dispatcher handles HBlank before VBlank. Deliver
    // VBlank through the guest immediately after the scroll update.
    const u32 irq = vm_emulatedIfImeIe;
    const bool vblank = (irq & (irq >> 17) & 1u) != 0;
    u32 flags;
    u32 scroll;
    u16 value;
    const u16 line = reg<u16>(0x04000006);
    const u32 handler = reg<u32>(0x03007FFC);
    if (irq_scanlineSlot == 0x030014C8 && handler == 0x03001934 &&
        reg<u32>(0x03001904) == 0x080009DD)
    {
        const u8 task = reg<u8>(0x0201AC58);
        if (task >= 16)
            return false;
        const u16 offset = reg<u16>(0x03003BC0 + task * 40 + 12);
        // DS lines 160..191 all read as GBA line 160.
        value = line >= 80 && line <= 192 ? 512 - offset : offset;
        flags = 0x030014D4;
        scroll = 0x12;
    }
    else if (!vblank && irq_scanlineSlot == 0x03003100 && handler == 0x03003580 &&
             reg<u32>(0x0300354C) == 0x080007DD)
    {
        const u32 state = reg<u32>(0x02039A2C);
        if ((state & 1) || state - 0x02000000u > 0x40000 - 0x1C)
            return false;
        value = reg<u16>(state + (line < 80 ? 0x18 : 0x1A));
        flags = 0x0300310C;
        scroll = 0x10;
    }
    else
        return false;

    reg<u16>(0x04000000 + scroll) = value;
    *reinterpret_cast<u16*>(emu_ioRegisters + scroll) = value;
    reg<u16>(0x03007FF8) = reg<u16>(0x03007FF8) | 2;
    reg<u16>(flags) = reg<u16>(flags) | 2;
    vm_emulatedIfImeIe = irq & ~2u;
    return !vblank; // false dispatches the remaining interrupt
}
