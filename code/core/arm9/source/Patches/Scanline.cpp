#include "common.h"
#include "Scanline.h"
#include "Peripherals/RomGpio/RtcPersistence.h"
#include "MemoryEmulator/RomDefs.h"
#include "Emulator/IoRegisters.h"
#include "VirtualMachine/VMDtcm.h"

// A zero slot keeps ordinary IRQs on the ITCM path. Publish the slot last.
extern "C" volatile u32 irq_scanlineSlot;
extern "C" volatile u32 irq_scanlineCallback;
extern "C" volatile u32 irq_scanlineAlternate;

namespace
{
    template<typename T>
    inline volatile T& reg(u32 address)
    {
        return *reinterpret_cast<volatile T*>(address);
    }

    constexpr u32 lazarusGrass = 0x080B5199;

    inline void writeScroll(u32 offset, u16 value)
    {
        reg<u16>(0x04000000 + offset) = value;
        *reinterpret_cast<u16*>(emu_ioRegisters + offset) = value;
    }

    inline void grassScroll(u32 table, u16 line)
    {
        if (line >= 160)
            return;
        const u16 x = reg<u16>(table + 2 * (960 + line));
        writeScroll(0x14, x);
        writeScroll(0x18, x);
        writeScroll(0x1C, x);
    }
}

// Match the IRQ dispatcher, HBlank wrapper and complete leaf including its
// literal pool. The same game code can identify unrelated ROM revisions.
[[gnu::section(".ewram.scanline"), gnu::noinline]]
void irq_identifyScanline(const u8* rom, u32 loadedBytes)
{
    using RtcPersistence::CalculateFnv1a;
    irq_scanlineSlot = 0;
    irq_scanlineAlternate = 0;
    if (loadedBytes != ROM_LINEAR_SIZE)
        return;
    if (CalculateFnv1a(rom + 0x26C, 0x15C) == 0x0A54B370 &&
        CalculateFnv1a(rom + 0x9DC, 0x30) == 0xF0837B4C &&
        CalculateFnv1a(rom + 0x1794A4, 0x44) == 0xAE546BC6)
    {
        // The city split and grass ripple share a wrapper but use different tables.
        if (CalculateFnv1a(rom + 0xB5198, 0x3C) == 0x8DEBEECF)
            irq_scanlineAlternate = lazarusGrass;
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
    else if (CalculateFnv1a(rom + 0x26C, 0x15C) == 0x0ACE2980 &&
             CalculateFnv1a(rom + 0x9DC, 0x30) == 0xCE603710 &&
             CalculateFnv1a(rom + 0xB4308, 0x3C) == 0xDC824A85)
    {
        irq_scanlineCallback = 0x080B4309;
        irq_scanlineSlot = 0x030014C4;
    }
}

// ITCM has checked the live callback (matched leaf or null). All matched
// wrappers acknowledge even a null callback, without touching scroll state.
extern "C" [[gnu::section(".ewram.scanline")]] bool irq_tryScanline(u32 callback)
{
    // These dispatchers handle HBlank before VBlank.
    const u32 irq = vm_emulatedIfImeIe;
    const bool vblank = (irq & (irq >> 17) & 1u) != 0;
    const u32 slot = irq_scanlineSlot;
    const u16 line = reg<u16>(0x04000006);
    const u32 handler = reg<u32>(0x03007FFC);
    if (slot == 0x030014C8 && handler == 0x03001934 && reg<u32>(0x03001904) == 0x080009DD)
    {
        if (callback == lazarusGrass)
            grassScroll(0x0201E060, line);
        else if (callback)
        {
            const u8 task = reg<u8>(0x0201AC58);
            if (task >= 16)
                return false;
            const u16 offset = reg<u16>(0x03003BC0 + task * 40 + 12);
            // DS lines 160..191 all read as GBA line 160.
            writeScroll(0x12, line >= 80 && line <= 192 ? 512 - offset : offset);
        }
    }
    else if (slot == 0x03003100 && handler == 0x03003580 && reg<u32>(0x0300354C) == 0x080007DD)
    {
        if (callback)
        {
            const u32 state = reg<u32>(0x02039A2C);
            if ((state & 1) || state - 0x02000000u > 0x40000 - 0x1C)
                return false;
            writeScroll(0x10, reg<u16>(state + (line < 80 ? 0x18 : 0x1A)));
        }
    }
    else if (slot == 0x030014C4 && handler == 0x03001930 && reg<u32>(0x03001900) == 0x080009DD)
    {
        if (callback)
            grassScroll(0x0201C2F4, line);
    }
    else
        return false;

    const u32 flags = slot + 12;
    reg<u16>(0x03007FF8) = reg<u16>(0x03007FF8) | 2;
    reg<u16>(flags) = reg<u16>(flags) | 2;
    vm_emulatedIfImeIe = irq & ~2u;
    return !vblank; // false dispatches the remaining interrupt
}
