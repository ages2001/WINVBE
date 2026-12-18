/* gcc -Wall -Wextra -Wno-unused-function -o snbtest snbtest.c ../patch/i915core.c
   Run without arguments for synthetic tests, or pass a W520 VBIOS dump
   to check the OEM mode in a memory copy of that image as well. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../nt/mini/snb.h"

static u8 rom[65536], saved[65536], edid[128];
enum { TABLE = 0x200, VBT = 0x800, BDB = VBT + 48, OEM = BDB + 22 + 4, BASE = OEM + 5 };

static void put16(int i, int v)
{
    rom[i] = (u8)v;
    rom[i + 1] = (u8)(v >> 8);
}

static void panel(void)
{
    /* 1920x1080, 139 MHz, 2050 x 1130 total */
    static const u8 timing[18] = {
        0x4c,0x36,0x80,0x82,0x70,0x38,0x32,0x40,0x3c,0x30,0xaa,0,0x58,0xc1,0x10,0,0,0x18
    };
    int i;
    memset(edid, 0, sizeof(edid));
    memset(edid + 1, 0xff, 6);
    edid[20] = 0x80;
    memcpy(edid + 54, timing, sizeof(timing));
    for (i = 0; i < 127; i++) edid[127] -= edid[i];
}

static void build(void)
{
    int i;
    memset(rom, 0, sizeof(rom));
    rom[0] = 0x55; rom[1] = 0xaa; rom[2] = 128;
    put16(0x18, 0x40); put16(0x1a, VBT);
    memcpy(rom + 0x40, "PCIR", 4); put16(0x44, 0x8086); put16(0x46, 0x0106);
    memcpy(rom + VBT, "$VBT", 4);
    put16(VBT + 22, 48); put16(VBT + 24, 512); put16(VBT + 28, BDB - VBT);
    memcpy(rom + BDB, "BIOS_DATA_BLOCK ", 16);
    put16(BDB + 18, 22); put16(BDB + 20, BASE + 156 - BDB);
    rom[BDB + 22] = 1; put16(BDB + 23, 1);
    rom[OEM] = 20; put16(OEM + 1, 158); rom[OEM + 3] = 6; rom[OEM + 4] = 26;
    for (i = 0; i < 22; i++) {
        int e = TABLE + 5 * i;
        int n = i - 4;
        rom[e] = i < 4 ? 0x30 + i : 0x60 + n;
        rom[e + 1] = i < 4 ? 8 : 8 << (n % 3);
        put16(e + 2, i < 4 ? 0x400 : BASE + n / 3 * 26);
    }
    rom[TABLE + 22 * 5] = 0xff;
    for (i = 0; i < 6; i++) {
        int o = BASE + 26 * i;
        if (i < 2) { rom[o] = 3; rom[o+1] = 0xff; }
        rom[o+6] = 7; rom[o+7] = 60;
    }
}

static void refused(void)
{
    u16 first = 0;
    memcpy(saved, rom, sizeof(rom));
    assert(snb_add_mode(rom, edid, &first) && first == 0);
    assert(!memcmp(saved, rom, sizeof(rom)));
}

static void check_mode(int index)
{
    u16 vbt, first = 0, base = snb_oem_table(rom, 512UL * rom[2], &vbt);
    int i, slot = base + 26 * index;
    u8 sum = 0;
    memcpy(saved, rom, sizeof(rom));
    assert(base && !snb_add_mode(rom, edid, &first) && first == 0x160 + 3 * index);
    assert(rom[slot] == 3 && rom[slot+1] == 0xff);
    assert(edidx_w16(rom + slot + 2) == 1920 && edidx_w16(rom + slot + 4) == 1080);
    assert(rom[slot+6] == 7 && rom[slot+7] == 60);
    assert(!memcmp(rom + slot + 8, edid + 54, 18));
    for (i = 0; i < 65536; i++) {
        sum += rom[i] - saved[i];
        if ((i < slot || i >= slot + 26) && i != vbt + 26) assert(rom[i] == saved[i]);
    }
    assert(!sum);
}

int main(int argc, char **argv)
{
    int i;
    panel(); build(); check_mode(2);
    build(); rom[BASE + 52 + 25] = 1; check_mode(3);
    build(); edid[127]++; refused();
    panel(); edid[71] |= 0x80; edid[127] ^= 0x80; refused();
    panel(); edid[20] = 0; edid[127] ^= 0x80; refused();
    panel(); edid[55] -= 9; edid[127] += 9; refused(); /* 50 Hz */
    panel(); put16(0x44, 0x10de); refused();
    build(); put16(0x46, 0x1912); refused();
    build(); rom[2] = 4; refused();
    build(); put16(0x1a, 0xfff0); refused();
    build(); put16(VBT + 22, 0); refused();
    build(); put16(VBT + 22, 49); refused();
    build(); put16(VBT + 30, 1); refused();
    build(); put16(BDB + 18, 0xffff); refused();
    build(); put16(BDB + 20, 0xffff); refused();
    build(); put16(OEM + 1, 159); refused();
    build(); rom[OEM + 4] = 28; refused();
    build(); put16(TABLE + 10 * 5 + 2, BASE); refused();
    build(); for (i = 2; i < 6; i++) rom[BASE + 26 * i + 25] = 1;
    refused();
    puts("Sandy Bridge OEM mode and rejection tests passed");
    if (argc == 2) {
        FILE *f = fopen(argv[1], "rb");
        if (!f || fread(rom, 1, sizeof(rom), f) != sizeof(rom)) return 1;
        fclose(f);
        check_mode(2);
        puts("W520 VBIOS copy passed");
    }
    return 0;
}
