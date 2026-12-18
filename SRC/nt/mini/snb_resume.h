/* Intel HD Graphics 3000 resume on the x86 PnP miniport.
   The W520 video BIOS can report a successful mode set with the panel
   still off if the output selection in its scratch register was lost. */

static int snb_display(const ULONG *cfg)
{
    return cfg[0] == 0x01268086UL && (cfg[2] >> 24) == 0x03;
}

/* Windows 2000 SP4 exports the PCI routines but omits them from
   VideoPortGetProcAddress. Limit this fallback to the tested GPU. */
static void snb_probe(DEVEXT *dx)
{
    ULONG cfg[16];
    if (dx->level < 50 || dx->pci_ok) return;
    if (VideoPortGetBusData(dx, PCIConfiguration, 0, cfg, 0, sizeof(cfg)) != sizeof(cfg) ||
        !snb_display(cfg)) return;
    memcpy(dx->pcicfg, cfg, sizeof(cfg));
    dx->getbus = VideoPortGetBusData;
    dx->setbus = VideoPortSetBusData;
    dx->pci_ok = 1;
}

static int snb_sleep(const DEVEXT *dx, ULONG state)
{
    return dx->pci_ok && snb_display(dx->pcicfg) &&
           (state == VideoPowerStandBy || state == VideoPowerSuspend || state == VideoPowerOff);
}

/* A reset can leave just the read-only BAR type bits. Never replace a
   nonzero address assigned by PnP. Check all BARs before the first write. */
static int snb_restore_pci(DEVEXT *dx, const ULONG *now)
{
    static const UCHAR flags[6] = { 15, 0, 15, 0, 3, 0 }; /* two 64-bit MMIO BARs, I/O */
    ULONG i, *saved = dx->pcicfg;
    USHORT command;
    int changed = 0;
    if (!snb_display(now)) return 0;
    for (i = 4; i < 10; i++)
        if (now[i] != saved[i] && now[i] && now[i] != (saved[i] & flags[i - 4]))
            return 0;
    for (i = 4; i < 10; i++) {
        if (now[i] == saved[i]) continue;
        if (dx->setbus(dx, PCIConfiguration, 0, &saved[i], i * 4, 4) != 4) return 0;
        changed = 1;
    }
    command = (USHORT)(now[1] | (saved[1] & 7));
    if (command != (USHORT)now[1])
        return dx->setbus(dx, PCIConfiguration, 0, &command, 4, 2) == 2;
    return changed;
}

typedef struct {
    USHORT port;
    USHORT output;             /* zero to sample, otherwise try to restore */
} SNB_OUTPUT;

/* Videoport serializes mode requests. Keep the index/data transaction
   together without a context switch. All PCI calls stay at PASSIVE_LEVEL. */
static BOOLEAN NTAPI snb_output_io(PVOID context)
{
    SNB_OUTPUT *io = context;
    USHORT data = io->port + 4;
    ULONG value;
    outl(io->port, 0x4F040);
    value = inl(data);
    if (!io->output)
        io->output = (USHORT)value;
    else if (!(value & 0xFFFF)) {
        outl(io->port, 0x4F040);
        outl(data, value | io->output);
    }
    return TRUE;
}

static USHORT snb_output(DEVEXT *dx, USHORT output)
{
    ULONG cfg[16], bar = dx->pcicfg[8];  /* BAR4, 64-byte I/O range */
    SNB_OUTPUT io;
    if (!dx->pci_ok || !dx->getbus || (bar & 63) != 1 || bar < 0x1001 || bar > 0xFFC1) return 0;
    if (dx->getbus(dx, PCIConfiguration, 0, cfg, 0, sizeof(cfg)) != sizeof(cfg) ||
        !snb_display(cfg) || !(cfg[1] & 1) ||
        memcmp(&cfg[4], &dx->pcicfg[4], 6 * sizeof(ULONG))) return 0;
    io.port = (USHORT)(bar & ~63UL);
    io.output = output;
    if (!VideoPortSynchronizeExecution(dx, VpLowPriority, snb_output_io, &io)) return 0;
    return io.output;
}

/* Consume the request even if the device has disappeared or moved.
   A later desktop mode change must never replay a stale selection. */
static void snb_before_mode(DEVEXT *dx)
{
    if (!dx->resume_pending || dx->adapter_power != VideoPowerOn) return;
    dx->resume_pending = 0;
    if (dx->panel_output == 0x0008 || dx->panel_output == 0x0800)
        snb_output(dx, dx->panel_output);
}

static void snb_after_mode(DEVEXT *dx)
{
    if (dx->adapter_power == VideoPowerOn && dx->pci_ok && snb_display(dx->pcicfg))
        dx->panel_output = snb_output(dx, 0);
}
