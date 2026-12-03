#include "common.h"
#include "FlashBus.h"
#include "Save.h"

namespace
{
enum class Phase : u8 { Ready, Unlock2, Command, Program, Bank, EraseUnlock1, EraseUnlock2, EraseConfirm };
struct BusState
{
    Phase phase;
    u8 identifying;
    u8 bank;
};
constexpr u16 unlock1 = 0x5555;
constexpr u16 unlock2 = 0x2AAA;
}

// Layout and phases shared with the IRQ-masked FlashBusHandlers fast paths.
static_assert(__builtin_offsetof(BusState, phase) == 0 && __builtin_offsetof(BusState, identifying) == 1 &&
              __builtin_offsetof(BusState, bank) == 2);
static_assert(static_cast<u8>(Phase::Ready) == 0 && static_cast<u8>(Phase::Unlock2) == 1 &&
              static_cast<u8>(Phase::Command) == 2 && static_cast<u8>(Phase::Program) == 3);
extern "C" {
[[gnu::section(".ewram.bss")]] BusState flashBus;
}

extern "C" [[gnu::section(".ewram")]] void flash_busReset()
{
    flashBus.phase = Phase::Ready;
    flashBus.identifying = false;
    flashBus.bank = 0;
}

extern "C" [[gnu::section(".ewram")]] u32 flash_busRead8(u32 address)
{
    const u16 offset = address;
    if (flashBus.identifying && offset <= 1)
        return offset ? 0x09 : 0xC2; // MX29L010 device and manufacturer.
    return sav_flashReadByte((flashBus.bank << 16) | offset);
}

extern "C" [[gnu::section(".ewram")]] void flash_busWrite8(u32 address, u32 data)
{
    const u16 offset = address;
    const u8 value = data;
    const auto previous = flashBus.phase;
    flashBus.phase = Phase::Ready;
    // Command bytes, including F0, are ordinary payload in program mode.
    if (previous == Phase::Program)
    {
        sav_flashProgramByte((flashBus.bank << 16) | offset, value);
        return;
    }
    if (value == 0xF0)
    {
        flashBus.identifying = false;
        return;
    }
    switch (previous)
    {
        case Phase::Ready:
            if (offset == unlock1 && value == 0xAA) flashBus.phase = Phase::Unlock2;
            break;
        case Phase::Unlock2:
            if (offset == unlock2 && value == 0x55) flashBus.phase = Phase::Command;
            break;
        case Phase::Command:
            if (offset != unlock1 || flashBus.identifying) break;
            switch (value)
            {
                case 0x90: flashBus.identifying = true; break;
                case 0xA0: flashBus.phase = Phase::Program; break;
                case 0xB0: flashBus.phase = Phase::Bank; break;
                case 0x80: flashBus.phase = Phase::EraseUnlock1; break;
            }
            break;
        case Phase::Bank:
            if (offset == 0 && value <= 1) flashBus.bank = value;
            break;
        case Phase::EraseUnlock1:
            if (offset == unlock1 && value == 0xAA) flashBus.phase = Phase::EraseUnlock2;
            break;
        case Phase::EraseUnlock2:
            if (offset == unlock2 && value == 0x55) flashBus.phase = Phase::EraseConfirm;
            break;
        case Phase::EraseConfirm:
            if (value == 0x30)
                sav_flashEraseSectors(((flashBus.bank << 16) | offset) >> 12, 1);
            else if (offset == unlock1 && value == 0x10)
                sav_flashEraseSectors(0, 32);
            break;
        case Phase::Program:
            break;
    }
}
