/* gcc -std=c99 -Wall -Wextra -o snbresumetest snbresumetest.c
   Exercise the miniport helpers with simulated PCI and indexed I/O. */
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define NTAPI
#define TRUE 1
typedef uint8_t UCHAR, BOOLEAN;
typedef uint16_t USHORT;
typedef uint32_t ULONG;
typedef void *PVOID;
enum { VideoPowerOn = 1, VideoPowerStandBy, VideoPowerSuspend, VideoPowerOff };
enum { PCIConfiguration = 4, VpLowPriority = 0 };
typedef ULONG (*BUS)(PVOID, int, ULONG, PVOID, ULONG, ULONG);
typedef struct {
    int level, pci_ok;
    ULONG pcicfg[16], adapter_power;
    BUS getbus, setbus;
    USHORT panel_output;
    UCHAR resume_pending;
} DEVEXT;

static ULONG pci[16] = { 0x01268086, 7, 0x03000000, 0, 0xf0000004, 0, 0xe000000c, 0, 0xde01 };
static ULONG scratch, reads, writes, pci_writes, available = sizeof(pci);
static int synchronized, indexed, fail_write;

static ULONG VideoPortGetBusData(PVOID hw, int type, ULONG slot, PVOID p, ULONG off, ULONG n)
{
    assert(hw && !synchronized && type == PCIConfiguration && !slot && !off && n == sizeof(pci));
    memcpy(p, pci, available);
    return available;
}

static ULONG VideoPortSetBusData(PVOID hw, int type, ULONG slot, PVOID p, ULONG off, ULONG n)
{
    assert(hw && !synchronized && type == PCIConfiguration && !slot);
    assert((off == 4 && n == 2) || (off >= 16 && off <= 36 && n == 4));
    if (fail_write) return 0;
    memcpy((UCHAR *)pci + off, p, n);
    pci_writes++;
    return n;
}

static BOOLEAN VideoPortSynchronizeExecution(PVOID hw, int priority, BOOLEAN (*fn)(PVOID), PVOID ctx)
{
    assert(hw && !synchronized && priority == VpLowPriority);
    synchronized = 1;
    assert(fn(ctx) && !indexed);
    synchronized = 0;
    return TRUE;
}

static void outl(USHORT port, ULONG value)
{
    assert(synchronized);
    if (port == 0xde00) {
        assert(value == 0x4f040 && !indexed);
        indexed = 1;
    } else {
        assert(indexed && port == 0xde04);
        indexed = 0;
        scratch = value;
        writes++;
    }
}

static ULONG inl(USHORT port)
{
    assert(synchronized && indexed && port == 0xde04);
    indexed = 0;
    reads++;
    return scratch;
}

#include "../nt/mini/snb_resume.h"

int main(void)
{
    static const ULONG bad_bars[] = { 0, 0x401, 0xde00, 0xde05, 0xde21, 0x1de01 };
    DEVEXT dx = { .level = 50, .adapter_power = VideoPowerOn };
    ULONG st, i;
    available = 2;
    snb_probe(&dx);
    assert(!dx.pci_ok && !snb_sleep(&dx, VideoPowerOff));
    available = sizeof(pci);
    pci[0] = 0x01168086;
    snb_probe(&dx);
    assert(!dx.pci_ok);
    pci[0] = 0x01268086;
    pci[2] = 0x06000000;
    snb_probe(&dx);
    assert(!dx.pci_ok);
    pci[2] = 0x03000000;
    snb_probe(&dx);
    assert(dx.pci_ok && dx.getbus && dx.setbus);
    for (st = 0; st <= 7; st++)
        assert(snb_sleep(&dx, st) == (st >= VideoPowerStandBy && st <= VideoPowerOff));

    scratch = 0xbeef0008;
    snb_after_mode(&dx);
    assert(dx.panel_output == 8 && reads == 1 && !writes);
    dx.resume_pending = 1;
    dx.adapter_power = VideoPowerOff;
    scratch = 0x12340000;
    snb_before_mode(&dx);
    snb_after_mode(&dx);
    assert(dx.resume_pending && reads == 1 && !writes);

    pci[1] = 0x100;
    pci[4] = 4;
    pci[8] = 0x5001;   /* reassigned, even if another BAR looks lost */
    assert(!snb_restore_pci(&dx, pci) && !pci_writes);
    pci[8] = 1;
    pci[0] = 0xffffffff;
    assert(!snb_restore_pci(&dx, pci) && !pci_writes);
    pci[0] = dx.pcicfg[0];
    fail_write = 1;
    assert(!snb_restore_pci(&dx, pci) && pci[1] == 0x100);
    fail_write = 0;
    assert(snb_restore_pci(&dx, pci) && pci_writes == 3 && pci[1] == 0x107);
    assert(!snb_restore_pci(&dx, pci));
    dx.adapter_power = VideoPowerOn;
    snb_before_mode(&dx);
    assert(!dx.resume_pending && scratch == 0x12340008 && writes == 1);
    scratch = 0;
    snb_before_mode(&dx);
    assert(!scratch && writes == 1);

    dx.panel_output = 0x0800;
    dx.resume_pending = 1;
    snb_before_mode(&dx);
    assert(scratch == 0x0800 && writes == 2);
    scratch = 2;
    dx.resume_pending = 1;
    snb_before_mode(&dx);
    assert(scratch == 2 && writes == 2);
    snb_after_mode(&dx);
    scratch = 0;
    dx.resume_pending = 1;
    snb_before_mode(&dx);
    assert(!scratch && writes == 2);

    reads = 0;
    dx.panel_output = 8;
    dx.resume_pending = 1;
    pci[8] = 0x5001;
    snb_before_mode(&dx);
    assert(!dx.resume_pending && !reads && writes == 2);
    pci[8] = dx.pcicfg[8];
    snb_before_mode(&dx);
    pci[1] &= ~1U;
    snb_after_mode(&dx);
    pci[1] |= 1;
    available = 2;
    snb_after_mode(&dx);
    available = sizeof(pci);
    pci[0] = 0x01168086;
    snb_after_mode(&dx);
    pci[0] = dx.pcicfg[0];
    for (i = 0; i < sizeof(bad_bars) / sizeof(bad_bars[0]); i++) {
        pci[8] = dx.pcicfg[8] = bad_bars[i];
        snb_after_mode(&dx);
    }
    assert(!reads && !dx.panel_output);
    puts("HD 3000 PCI and panel resume tests passed");
    return 0;
}
