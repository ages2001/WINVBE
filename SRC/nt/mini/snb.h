/* Sandy Bridge mobile VBIOS, used only on a private 64 KB emulator copy.
   The VBT layout is documented in Linux i915/display/intel_vbt_defs.h
   (bdb_header, bdb_oem_custom and oem_mode). */
#ifndef WVB_SNB_H
#define WVB_SNB_H

#include <string.h>
#include "../../drv/edidx.h"
#include "../../patch/i915core.h"

static int snb_mobile(u16 dev)
{
    return dev == 0x0106 || dev == 0x0116 || dev == 0x0126;
}

/* Find BDB block 20, following the offsets in the option ROM and VBT.
   Only accept the six 26-byte OEM records used by this generation. */
static u16 snb_oem_table(u8 *rom, u32 size, u16 *vbt)
{
    u32 pci, v, b, p, end, len;
    if (size < 0x40 || size > 65536 || rom[0] != 0x55 || rom[1] != 0xAA) return 0;
    pci = edidx_w16(rom + 0x18);
    if (pci + 8 > size || memcmp(rom + pci, "PCIR", 4) || edidx_w16(rom + pci + 4) != 0x8086)
        return 0;
    if (!snb_mobile(edidx_w16(rom + pci + 6))) return 0;
    v = edidx_w16(rom + 0x1A);
    if (v + 32 > size || memcmp(rom + v, "$VBT", 4)) return 0;
    len = edidx_w16(rom + v + 22);
    end = v + edidx_w16(rom + v + 24);
    b = v + edidx_w16(rom + v + 28);
    if (end > size || len < 32 || edidx_w16(rom + v + 30) || b < v + len || b + 22 > end ||
        memcmp(rom + b, "BIOS_DATA_BLOCK ", 16)) return 0;
    p = b + edidx_w16(rom + b + 18);
    len = edidx_w16(rom + b + 20);
    if (p < b + 22 || p > b + len || b + len > end) return 0;
    end = b + len;
    while (p + 3 <= end) {
        len = edidx_w16(rom + p + 1);
        if (p + 3 + len > end) return 0;
        if (rom[p] == 20) {
            if (len != 2 + 6 * 26 || rom[p + 3] != 6 || rom[p + 4] != 26) return 0;
            *vbt = (u16)v;
            return (u16)(p + 5);
        }
        p += 3 + len;
    }
    return 0;
}

/* Intel 60h..71h point at the OEM records, not at bare DTDs. Verify
   the mode numbers, colour depths and pointers independently of the VBT. */
static int snb_mode_table(VBMAP *m, u16 base)
{
    static const u8 depth[] = { 8, 16, 32 };
    u32 start = 0x40;
    while (vb_find_next(m, start)) {
        u16 i, j;
        for (i = 0; i + 18 <= m->count; i++) {
            VBMODE md;
            for (j = 0; j < 18; j++) {
                vb_get_mode(m, i + j, &md);
                if (md.mode != 0x60 + j || md.bpp != depth[j % 3] ||
                    md.res != base + (j / 3) * 26) break;
            }
            if (j == 18) return 1;
        }
        start = (u32)m->table + 1;
    }
    return 0;
}

/* Use only the panel's own progressive 60 Hz base-block timing. Return
   the first of three VBE numbers to query with 4F01h, or an error. */
static const char *snb_add_mode(u8 *rom, const u8 *edid, u16 *first)
{
    static const u8 empty[26] = { 0, 0, 0, 0, 0, 0, 7, 60 };
    VBMAP m = { rom, (u32)rom[2] * 512, 0, 0, BT_UNKNOWN };
    EDIDTM t;
    u16 vbt, base, i, j;
    u8 sum = 0, *o;
    for (i = 0; i < 128; i++) sum += edid[i];
    if (sum || memcmp(edid, "\0\377\377\377\377\377\377\0", 8) || !(edid[20] & 0x80) ||
        !edidx_dtd(edid + 54, &t) || (edid[71] & 0x80) || t.hz != 60 ||
        t.ha < 640 || t.va < 480 || !t.hsw || !t.vsw ||
        t.hso + t.hsw > t.hb || t.vso + t.vsw > t.vb)
        return "need a valid 60 Hz digital panel EDID";
    base = snb_oem_table(rom, m.size, &vbt);
    if (!base || !snb_mode_table(&m, base)) return "unrecognized OEM mode table";
    for (i = 0; i < 6; i++) {
        o = rom + base + i * 26;
        if (memcmp(o, empty, sizeof(empty))) continue;
        o[0] = 3; o[1] = 0xFF;                 /* enabled, all outputs */
        o[2] = (u8)t.ha; o[3] = (u8)(t.ha >> 8);
        o[4] = (u8)t.va; o[5] = (u8)(t.va >> 8);
        memcpy(o + 8, edid + 54, 18);
        /* Preserve the original VBT and option ROM byte sums. */
        for (j = 0; j < sizeof(empty); j++) sum += o[j] - empty[j];
        rom[vbt + 26] -= sum;
        *first = 0x160 + 3 * i;
        return NULL;
    }
    return "no free OEM mode";
}
#endif
