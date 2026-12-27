#!/usr/bin/env python3
"""Linked DMA ROM boundaries, noncontiguous backing and fixed-source VRAM fills.

Synthetic ROM bytes only. Counts instructions, not physical ARM9 cycles.
Does not model SD/cache coherency, IRQ timing, or hardware DMA.
"""
import argparse
import json
import struct
from pathlib import Path
from unicorn import Uc, UC_ARCH_ARM, UC_MODE_ARM, UC_HOOK_CODE, UC_HOOK_MEM_WRITE
from unicorn.arm_const import UC_ARM_REG_R0, UC_ARM_REG_R1, UC_ARM_REG_R2, UC_ARM_REG_R3, UC_ARM_REG_PC, UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_CPSR
from test_hicode_dispatch_elf import REGS, load_elf

p=argparse.ArgumentParser()
p.add_argument('elf',type=Path)
p.add_argument('--output',type=Path)
args=p.parse_args()
symbols,sections=load_elf(args.elf)
results=[]
for width in (2,4):
    for distance in (2,4,16,32):
        if distance%width: continue
        for mirror in (0x08000000,0x0a000000,0x0c000000):
            for length in (distance+width,distance+64,4096+distance+32):
                cpu=Uc(UC_ARCH_ARM,UC_MODE_ARM)
                for base,size in [(0,0x8000),(0x02000000,0x400000),(0x03000000,0x10000),
                    (0x04000000,0x2000),(0x06800000,0x100000),(0xffff8000,0x8000)]:
                    cpu.mem_map(base,size)
                for address,data in sections: cpu.mem_write(address,data)
                cache=symbols['sdc_cache']
                table=symbols['sdc_romBlockToCacheBlock']
                logical=0x200000
                data=bytes((i*37+i//4096*19)&255 for i in range(3*4096))
                for block,slot in enumerate((7,1,23)):
                    cpu.mem_write(cache+slot*4096,data[block*4096:(block+1)*4096])
                    cpu.mem_write(table+(logical//4096+block)*4,struct.pack('<I',cache+slot*4096))
                # Guest EWRAM is mirrored into ARM9 main RAM; use a disjoint
                # buffer and verify guards after the actual assembly copier.
                destination=0x02010000
                translated=0x02010000
                cpu.mem_write(translated-4,b'HEAD'+b'\xa5'*length+b'TAIL')
                cpu.reg_write(UC_ARM_REG_CPSR,0xd3)
                cpu.reg_write(UC_ARM_REG_SP,0x0300f000)
                cpu.mem_write(0x0300f000,struct.pack('<I',1))
                cpu.reg_write(UC_ARM_REG_LR,0x0300e000)
                values=(mirror+logical+4096-distance,destination,length,1)
                for reg,value in zip((UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3),values): cpu.reg_write(reg,value)
                count=[0]
                def hook(uc,pc,size,_):
                    count[0]+=1
                    assert pc!=symbols['sdc_loadRomBlockDirect'], 'unexpected backing miss'
                    assert pc!=symbols['dma_immTransferSafe16' if width==2 else 'dma_immTransferSafe32'], 'did not exercise fast path'
                dma_hook=cpu.hook_add(UC_HOOK_CODE,hook)
                cpu.emu_start(symbols['dma_immTransfer16' if width==2 else 'dma_immTransfer32'],0x0300e000,count=100000)
                assert cpu.reg_read(UC_ARM_REG_PC)==0x0300e000
                expected=data[4096-distance:4096-distance+length]
                actual=bytes(cpu.mem_read(translated,length))
                assert actual==expected,(width,distance,mirror,length,actual[:16].hex(),expected[:16].hex())
                assert bytes(cpu.mem_read(translated-4,4))==b'HEAD'
                assert bytes(cpu.mem_read(translated+length,4))==b'TAIL'
                last=int.from_bytes(expected[-width:],'little')
                if width==2: last|=last<<16
                assert struct.unpack('<I',cpu.mem_read(symbols['dma_transferRegister'],4))[0]==last
                results.append(dict(width=width,distance=distance,mirror=hex(mirror),bytes=length,
                    instructions=count[0],result='PASS'))
if 'selectClockBlock' in symbols:
    # The preceding DMA crossed three disjoint slots. Reuse the linked machine.
    assert all(cpu.mem_read(symbols['sdc_recent'] + 2*i, 2) == b'\x01\x00' for i in (7,1,23))

    # Scalar loads must credit the current physical slot, never a ROM page number.
    table_addr=symbols['memu_romHitReturns']
    assert table_addr%4==0,hex(table_addr)
    sites=struct.unpack('<6I', cpu.mem_read(table_addr,24))
    assert len(set(sites))==6
    def instruction(addr):
        assert addr%4==0 and 0<=addr<0x8000
        return struct.unpack('<I',cpu.mem_read(addr,4))[0]
    conds=(1,12,14,1,12,1)
    assert [instruction(site) for site in sites]==[(cond<<28)|0x012fff1e for cond in conds]
    cpu.reg_write(UC_ARM_REG_LR,0x0300e000)
    cpu.emu_start(symbols['memu_enableRomHitTracking'],0x0300e000,count=200)
    assert cpu.reg_read(UC_ARM_REG_PC)==0x0300e000
    for site,cond in zip(sites,conds):
        offset=(symbols['memu_markRomHit']-site-8)//4
        assert instruction(site)==(cond<<28)|0x0a000000|(offset&0xffffff)
    writes=[]
    watch=cpu.hook_add(UC_HOOK_MEM_WRITE, lambda uc,kind,addr,size,value,_: writes.append((addr,size)))
    for bits,mirror,offset,expected in ((8,0,5,0xab),(16,0,4,0xabcd),(16,0,5,0xab0000ab),
                                      (16,0x06000000,4,0xabcd),(16,0x02000000,5,0xab0000ab),
                                      (32,0,4,0x89ababcd)):
        entry='memu_load16RomHi' if mirror else f'memu_load{bits}RomContinue'
        guest=0x08678000+mirror+offset
        for slot in (None,-1,256,0,137,255):
            backing=cache+4096*slot if slot is not None else 0
            if backing:
                # Odd halfwords should rotate identically with either alignment model.
                cpu.mem_write(backing+4, b'\xab'*4 if bits==16 and offset&1 else b'\xcd\xab\xab\x89')
            cpu.mem_write(table+4*0x678,struct.pack('<I',backing))
            cpu.reg_write(REGS[8],guest)
            cpu.reg_write(REGS[11],table-0x20000)
            cpu.reg_write(REGS[12],guest>>12 if bits==16 else guest & ~0xc00)
            cpu.reg_write(UC_ARM_REG_LR,0x0300e000)
            stop=0x0300e000 if backing else symbols[f'memu_load{bits}RomCacheMiss']
            writes.clear()
            cpu.emu_start(symbols[entry],stop,count=80)
            case=(entry,hex(guest),slot)
            assert cpu.reg_read(UC_ARM_REG_PC)==stop and cpu.reg_read(REGS[8])==guest,case
            if backing:
                assert cpu.reg_read(REGS[9])==expected,case
            if backing and 0<=slot<256:
                recent=symbols['sdc_recent']+slot*2
                assert writes==[(recent,2)] and cpu.mem_read(recent,2)==b'\x01\x00',case
            else:
                assert not writes,case
    cpu.hook_del(watch)
    print('Scalar ROM hit credits, mirror, rotation, miss and backing bounds PASS')

    def choose(forbidden=0):
        cpu.reg_write(UC_ARM_REG_R0, forbidden)
        cpu.reg_write(UC_ARM_REG_LR, 0x0300e000)
        cpu.emu_start(symbols['selectClockBlock'], 0x0300e000, count=20000)
        assert cpu.reg_read(UC_ARM_REG_PC) == 0x0300e000
        return cpu.reg_read(UC_ARM_REG_R0)

    # Only slots 0..4 available. Two nested readers hold 0 and 1.
    cpu.mem_write(symbols['sBlockCount'], struct.pack('<I', 5))
    cpu.mem_write(symbols['sHand'], struct.pack('<I', 6))
    cpu.mem_write(symbols['sTabuLevel'], struct.pack('<I', 2))
    cpu.mem_write(symbols['sTabuBlocks'], struct.pack('<II', 0, 1))
    cpu.mem_write(symbols['sCacheBlockToRomBlock'], struct.pack('<5H', 0, 1, 20, 21, 22))
    cpu.mem_write(symbols['sdc_recent'], struct.pack('<5H', 1, 1, 0, 1, 0))
    assert choose(20 | 21 << 16) == 4
    assert choose(20 | 21 << 16) == 3
    assert choose(20 | 23 << 16) == 0xffff
    assert choose() == 4
    cpu.mem_write(symbols['sdc_recent'], struct.pack('<5H', *([1]*5)))
    assert choose() == 2
    if 'touchMixerTracks' in symbols:
        # Two score pointers, first/last active tracks, one inactive page.
        player,tracks=0x03007300,0x0203faa0
        def put32(addr,value):
            cpu.mem_write(addr,struct.pack('<I',value))

        # Publish only untouched static data after boot. Never replace a pinned patch.
        def map_linear(flash, jit=False, ring=2):
            cpu.mem_write(symbols['sJitEnabled'], bytes([jit]))
            put32(symbols['dma_mp2kHighRing'], ring)
            cpu.reg_write(UC_ARM_REG_R0, flash)
            cpu.reg_write(UC_ARM_REG_LR, 0x0300e000)
            cpu.emu_start(symbols['sdc_mapLinearData'], 0x0300e000, count=10000)
            assert cpu.reg_read(UC_ARM_REG_PC) == 0x0300e000

        cpu.mem_write(table, bytes(512*4))
        put32(table + 8, cache)
        for guards in ((0,), (1, True), (1, False, 1)):
            map_linear(*guards)
            assert cpu.mem_read(table, 512*4) == bytes(8) + struct.pack('<I', cache) + bytes(512*4-12)
        map_linear(1)
        for page in range(512):
            expected = 0 if page in (0, 0x1b8, 0x1dc, 0x1dd) else 0x02200000 + page*4096
            if page == 2:
                expected = cache
            assert cpu.mem_read(table + page*4, 4) == struct.pack('<I', expected), page
        # Cross into an executable-only patch. DMA must see original ROM data.
        put32(table + 0x1b8*4, cache)
        cpu.mem_write(0x023b7ffc, b'HEADSWI!')
        cpu.mem_write(cache, b'DATA')
        cpu.mem_write(symbols['sdc_recent'], bytes(512))
        for reg, value in enumerate((0x081b7ffc, destination, 8, 1)):
            cpu.reg_write(REGS[reg], value)
        cpu.reg_write(UC_ARM_REG_LR, 0x0300e000)
        cpu.emu_start(symbols['dma_immTransfer32'], 0x0300e000, count=2000)
        assert cpu.reg_read(UC_ARM_REG_PC) == 0x0300e000
        assert cpu.mem_read(destination, 8) == b'HEADDATA'
        assert cpu.mem_read(symbols['sdc_recent'], 512) == b'\x01\x00' + bytes(510)
        print('Linear ROM mapping, patch exclusions and cross-page DMA PASS')
        cpu.mem_write(table, bytes(512*4))

        pages=(0x610,0x611,0x612,0x613,0x614)
        cpu.mem_write(symbols['sCacheBlockToRomBlock'],struct.pack('<5H',*pages))
        for slot,page in enumerate(pages):
            put32(table+4*page,cache+4096*slot)
        put32(player,0x08610040)
        put32(player+0x30,0x08611008)
        for i,ptr in ((0,0x08612fff),(1,0x08614000),(2,0x07ffffff),
                      (3,0x0a000000),(4,0x08615000),(15,0x08613001)):
            track=tracks+i*0x50
            cpu.mem_write(track,b'\x7f' if i==1 else b'\x80')
            put32(track+0x40,ptr)
        # Poison the entries just outside the ROM table so a bounds error
        # would grant another chance to the otherwise inactive page.
        for page in (-1,8192):
            put32(table+4*page,cache+4096*4)
        guards=((symbols['dma_mp2kHighRing'],2),(0x03007ff0,0x0203e300),
                (0x0203e310,448),(player+0x2c,tracks),(player+8,16))
        for addr,value in guards:
            put32(addr,value)

        def touch_tracks():
            cpu.mem_write(symbols['sdc_recent'],bytes(512))
            cpu.reg_write(UC_ARM_REG_LR,0x0300e000)
            cpu.emu_start(symbols['touchMixerTracks'],0x0300e000,count=2000)
            assert cpu.reg_read(UC_ARM_REG_PC)==0x0300e000
            return cpu.mem_read(symbols['sdc_recent'],512)

        for addr,value in guards:
            put32(addr,value-1)
            assert touch_tracks()==bytes(512),hex(addr)
            put32(addr,value)
        assert touch_tracks()==struct.pack('<4H',1,1,1,1)+bytes(504)
        if 'rememberFieldPages' in symbols:
            def miss(callback, page, recent=bytes(512)):
                put32(0x030030f4, callback)
                cpu.mem_write(symbols['sdc_recent'], recent)
                cpu.reg_write(UC_ARM_REG_R0, page)
                cpu.reg_write(UC_ARM_REG_LR, 0x0300e000)
                cpu.emu_start(symbols['rememberFieldPages'], 0x0300e000, count=15000)
                assert cpu.reg_read(UC_ARM_REG_PC) == 0x0300e000
                return cpu.mem_read(symbols['sdc_recent'], 512)

            reverse = symbols['sCacheBlockToRomBlock']
            cpu.mem_write(reverse + 10, b'\xff' * 502)
            load, battle = 0x08056809, 0x08011101
            assert miss(load, 8191) == bytes(512)  # Valid page, never resident.
            assert miss(load, pages[0]) == bytes(512)
            put32(table+4*pages[0], cache+4096)
            warm = bytes(2) + b'\x01\x00' + bytes(508)
            assert miss(battle, 0) == warm  # Follow the new backing.
            put32(0x0203e310, 224)
            assert miss(battle, 0) == bytes(512)
            put32(0x0203e310, 448)
            for _ in range(15):
                miss(load, pages[1])
            miss(load, pages[2])
            miss(load, pages[4])
            assert miss(battle, 0) == struct.pack('<3H', 0, 1, 1) + bytes(506)
            put32(table+4*pages[2], 0)
            put32(table+4*pages[1], 0)
            assert miss(battle, 0) == bytes(512)
            for slot, page in enumerate(pages):
                put32(table+4*page, cache+4096*slot)
            # Full and sparse visits both restore surviving pages on entry.
            old = struct.pack('<H', 1) + bytes(510)
            assert miss(load, 8191, old) == struct.pack('<5H', *([1]*5)) + bytes(502)
            # One miss in a warm field must not keep the whole field hot in combat.
            assert miss(battle, 0) == bytes(512)
            # Move the first page to slot 4, drop its former occupant and reuse slot 0.
            put32(table+4*pages[0], cache+4096*4)
            put32(table+4*pages[4], 0)
            cpu.mem_write(reverse, struct.pack('<5H', 99, *pages[1:4], pages[0]))
            assert miss(load, 8191, old) == struct.pack('<5H', 0, 1, 1, 1, 1) + bytes(502)
            assert miss(load, 8191, old) == old  # Only once per visit.
            miss(battle, 0)
            put32(0x0203e310, 224)
            assert miss(load, 8191, old) == old
            put32(0x0203e310, 448)
            # Take a new snapshot without the last active track, then load it.
            cpu.mem_write(reverse, struct.pack('<5H', *pages))
            cpu.mem_write(reverse + 6, b'\xff\xff')
            put32(table+4*pages[3], 0)
            miss(battle, 0)
            cpu.mem_write(reverse, struct.pack('<5H', *pages))
            for slot, page in enumerate(pages):
                put32(table+4*page, cache+4096*slot)
            # Stop the real miss path at an empty CLOCK. Both the restored
            # field (slot 4) and newly active track (slot 3) need credit.
            put32(symbols['sBlockCount'], 0)
            put32(0x030030f4, load)
            cpu.mem_write(symbols['sCurrentFetch'], b'\xff\xff')
            cpu.reg_write(UC_ARM_REG_R0, 8191)
            cpu.reg_write(UC_ARM_REG_R1, 0xffff)
            cpu.reg_write(UC_ARM_REG_LR, 0x0300e000)
            cpu.emu_start(symbols['loadRomBlock'], 0x0300e000, count=20000)
            assert cpu.reg_read(UC_ARM_REG_PC) == 0x0300e000
            assert cpu.reg_read(UC_ARM_REG_R0) == 0
            assert cpu.mem_read(symbols['sdc_recent'], 512) == struct.pack('<5H', *([1]*5)) + bytes(502)
            put32(symbols['sBlockCount'], 5)
            touch_tracks()

        put32(symbols['sHand'],0)
        forbidden=pages[3] | pages[4] << 16
        assert choose(forbidden)==4
        # Nested readers and the IRQ-protected last track retain their credit.
        assert cpu.mem_read(symbols['sdc_recent'],10)==struct.pack('<5H',1,1,0,1,0)
        assert choose(forbidden)==2
        print('High mixer tracks, mode guards, residency and IRQ exclusions PASS')
    cpu.mem_write(symbols['sBlockCount'], bytes(4))
    assert choose() == 0xffff
    print('CLOCK DMA references, second chance, IRQ range, pinned and nested slots PASS')
if 'patch_mixerSlot' in symbols:
    # Use the BlocksDS image, including the real word fill routine. Stop at
    # the original dispatcher for excluded transfers (some target MMIO).
    cpu.hook_del(dma_hook)
    cpu.mem_map(0x05fff000,0x22000)
    cpu.mem_map(0x063ff000,0xa000)
    safe=symbols['dma_immTransferSafe16']
    cpu.hook_add(UC_HOOK_CODE,lambda uc,*_: uc.emu_stop(),begin=safe,end=safe)

    def fill(src=0x03007ffe,dst=0x06000000,size=4096,mode=0,src_step=0,dst_step=1,fast=False):
        cpu.mem_write(symbols['emu_ioRegisters'],bytes([mode | 0x80]))
        cpu.mem_write(symbols['dma_transferRegister'],b'INIT')
        cpu.reg_write(UC_ARM_REG_SP,0x0300f000)
        cpu.mem_write(0x0300f000,struct.pack('<i',dst_step))
        cpu.reg_write(UC_ARM_REG_LR,0x0300e000)
        for reg,value in zip((UC_ARM_REG_R0,UC_ARM_REG_R1,UC_ARM_REG_R2,UC_ARM_REG_R3),
                             (src,dst,size,src_step)):
            cpu.reg_write(reg,value)
        if fast:
            target=dst if dst<0x06010000 else dst+0x3f0000
            cpu.mem_write(src,b'\x2c\xa5')
            cpu.mem_write(target-4,b'HEAD'+bytes(size)+b'TAIL')
            if target!=dst:
                cpu.mem_write(dst,b'\x55'*size)
        cpu.emu_start(symbols['dma_immTransfer16'],0x0300e000,count=100000)
        assert cpu.reg_read(UC_ARM_REG_PC)==(0x0300e000 if fast else safe),(src,dst,size,mode,src_step,dst_step)
        if fast:
            assert cpu.mem_read(target-4,size+8)==b'HEAD'+b'\x2c\xa5'*(size//2)+b'TAIL'
            if target!=dst:
                assert cpu.mem_read(dst,size)==b'\x55'*size
        assert cpu.mem_read(symbols['dma_transferRegister'],4)==(b'\x2c\xa5'*2 if fast else b'INIT')

    for page in range(24):
        fill(dst=0x06000000+page*4096,mode=page%3,fast=True)
    fill(src=0x0203fffe,dst=0x06017ffc,size=4,fast=True)
    for mode in range(3,8):
        fill(mode=mode)
    for src in (0x02040000,0x03008000,0x04000000,0x08000000):
        fill(src=src)
    for dst in (0x02010000,0x05000000,0x06000002,0x0600fffc,0x06017ffc,0x06018000,0x07000000):
        fill(dst=dst)
    fill(size=0)
    fill(size=6)
    fill(src_step=-1)
    fill(dst_step=0)
    fill(dst_step=-1)
    print('Fixed-source VRAM fill, tile mode banks, guards and safe dispatch PASS')
print(f'{len(results)} linked DMA boundary/mirror/noncontiguous cases PASS; hardware NOT RUN')
if args.output: args.output.write_text(json.dumps(results,indent=2)+'\n',encoding='utf-8')
