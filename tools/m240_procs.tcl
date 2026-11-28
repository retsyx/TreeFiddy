# SPDX-License-Identifier: GPL-3.0-only
# Helper procs for the Logitech M240 nRF52820 over Pi bit-bang SWD.

# Mass-erase the chip via the Nordic CTRL-AP (ERASEALL): wipes all flash + UICR and clears APPROTECT.
# Never hold the core in reset during the erase - that gates the erase clock and it never completes.
proc m240_erase {} {
    poll off
    nrf52.dap apreg 1 0x04 0
    nrf52.dap apreg 1 0x04 1
    for {set i 0} {$i < 100} {incr i} {
        if {[nrf52.dap apreg 1 0x08] == 0} { break }
        sleep 50
    }
    nrf52.dap apreg 1 0x04 0
    set st [nrf52.dap apreg 1 0x0c]
    echo "m240: ERASEALL finished after ~[expr {$i*50}] ms, APPROTECTSTATUS=$st (1 = unlocked)"
    catch {nrf52.cpu arp_examine}
    poll on
    return $st
}

# Unlock the debug port only if APPROTECT is active (blank chips re-lock at every power-on).
proc m240_unlock {} {
    set st [nrf52.dap apreg 1 0x0c]
    if {$st == 1} { echo "APPROTECT: unlocked"; return 0 }
    echo "APPROTECT: LOCKED (status=$st) -> CTRL-AP ERASEALL"
    m240_erase
    return 1
}

# Report the chip state (used by setup), then release the debug power-up requests so the nRF52
# does not stay in its power-hungry debug-interface mode.
proc m240_check {} {
    set st [nrf52.dap apreg 1 0x0c]
    echo "m240: APPROTECTSTATUS=$st ([expr {$st == 1 ? {unlocked} : {LOCKED - run scripts/erase.sh}}])"
    if {$st == 1 && ![catch {mrw 0x10000100} part]} {
        echo "m240: FICR part = [format 0x%x $part] (0x52820 expected)"
    }
    nrf52.dap dpreg 4 0
}

# Make sure UICR.APPROTECT = HwDisabled (0x5A) so firmware can keep SWD open across resets.
proc m240_uicr_approtect_off {} {
    set u [mrw 0x10001208]
    if {($u & 0xff) != 0x5a} {
        echo "Programming UICR.APPROTECT = 0xFFFFFF5A (HwDisabled)"
        flash fillw 0x10001208 0xFFFFFF5A 1
    }
    echo "UICR.APPROTECT = [format 0x%08x [mrw 0x10001208]]"
}

# Always start from a freshly booted, running CPU: if the mouse is asleep (System OFF) a debugger sees an
# emulated System OFF where memory reads still work but the CPU cannot run OpenOCD's flash loader. A CTRL-AP
# soft reset wakes it; the firmware re-opens APPROTECT from UICR within microseconds of boot.
# DHCSR.C_DEBUGEN is set first: with it, MCUboot leaves its own and the updater's flash writable (no ACL
# lock, firmware/m240/sysbuild/mcuboot_hooks), so release images can be reflashed. Fails harmlessly on
# a locked chip.
proc m240_wake {} {
    catch {mww 0xE000EDF0 0xA05F0001}
    nrf52.dap apreg 1 0x00 1
    sleep 5
    nrf52.dap apreg 1 0x00 0
    sleep 100
    catch {nrf52.cpu arp_examine}
}

proc m240_flash {hexfile} {
    m240_wake
    m240_unlock
    halt
    # A running Zephyr image leaves the MPU on (SRAM = execute-never) and interrupts live;
    # OpenOCD's nrf5 loader runs from SRAM, so mask IRQs and switch the MPU off first.
    reg primask 1
    mww 0xE000ED94 0
    flash write_image erase $hexfile
    verify_image $hexfile
    m240_uicr_approtect_off
    reset run
    echo "m240_flash: done"
}
