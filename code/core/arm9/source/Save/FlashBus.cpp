#include "common.h"
#include "FlashBus.h"
#include "Save.h"

namespace
{
enum class Phase : u8 { Ready, Unlock2, Command, Program, Bank, EraseUnlock1, EraseUnlock2, EraseConfirm };
[[gnu::section(".ewram.bss")]] bool identifying;
[[gnu::section(".ewram.bss")]] u8 bank;
constexpr u16 unlock1 = 0x5555;
constexpr u16 unlock2 = 0x2AAA;
}

// The IRQ-masked memory handler advances these two unlock phases directly.
static_assert(static_cast<u8>(Phase::Ready) == 0 && static_cast<u8>(Phase::Unlock2) == 1 &&
              static_cast<u8>(Phase::Command) == 2);
extern "C" {
[[gnu::section(".ewram.bss")]] Phase flashBusPhase;
}

extern "C" [[gnu::section(".ewram")]] void flash_busReset()
{
    flashBusPhase = Phase::Ready;
    identifying = false;
    bank = 0;
}

extern "C" [[gnu::section(".ewram")]] u32 flash_busRead8(u32 address)
{
    const u16 offset = address;
    if (identifying && offset <= 1)
        return offset ? 0x09 : 0xC2; // MX29L010 device and manufacturer.
    return sav_flashReadByte((bank << 16) | offset);
}

extern "C" [[gnu::section(".ewram")]] void flash_busWrite8(u32 address, u32 data)
{
    const u16 offset = address;
    const u8 value = data;
    const auto previous = flashBusPhase;
    flashBusPhase = Phase::Ready;
    // Command bytes, including F0, are ordinary payload in program mode.
    if (previous == Phase::Program)
    {
        sav_flashProgramByte((bank << 16) | offset, value);
        return;
    }
    if (value == 0xF0)
    {
        identifying = false;
        return;
    }
    switch (previous)
    {
        case Phase::Ready:
            if (offset == unlock1 && value == 0xAA) flashBusPhase = Phase::Unlock2;
            break;
        case Phase::Unlock2:
            if (offset == unlock2 && value == 0x55) flashBusPhase = Phase::Command;
            break;
        case Phase::Command:
            if (offset != unlock1 || identifying) break;
            switch (value)
            {
                case 0x90: identifying = true; break;
                case 0xA0: flashBusPhase = Phase::Program; break;
                case 0xB0: flashBusPhase = Phase::Bank; break;
                case 0x80: flashBusPhase = Phase::EraseUnlock1; break;
            }
            break;
        case Phase::Bank:
            if (offset == 0 && value <= 1) bank = value;
            break;
        case Phase::EraseUnlock1:
            if (offset == unlock1 && value == 0xAA) flashBusPhase = Phase::EraseUnlock2;
            break;
        case Phase::EraseUnlock2:
            if (offset == unlock2 && value == 0x55) flashBusPhase = Phase::EraseConfirm;
            break;
        case Phase::EraseConfirm:
            if (value == 0x30)
                sav_flashEraseSectors(((bank << 16) | offset) >> 12, 1);
            else if (offset == unlock1 && value == 0x10)
                sav_flashEraseSectors(0, 32);
            break;
        case Phase::Program:
            break;
    }
}
