#!/usr/bin/env python3
"""Check i386 miniport imports against NT 3.1. The separate --pnp build
also requires the two Windows 2000 video port PCI routines."""
import struct, sys

NT31_VIDEOPRT = set(['VideoPortCompareMemory', 'VideoPortDisableInterrupt', 'VideoPortEnableInterrupt', 'VideoPortFreeDeviceBase', 'VideoPortGetDeviceBase', 'VideoPortGetDeviceData', 'VideoPortGetRegistryParameters', 'VideoPortInitialize', 'VideoPortInt10', 'VideoPortLogError', 'VideoPortMapMemory', 'VideoPortMoveMemory', 'VideoPortReadPortBufferUchar', 'VideoPortReadPortBufferUlong', 'VideoPortReadPortBufferUshort', 'VideoPortReadPortUchar', 'VideoPortReadPortUlong', 'VideoPortReadPortUshort', 'VideoPortReadRegisterBufferUchar', 'VideoPortReadRegisterBufferUlong', 'VideoPortReadRegisterBufferUshort', 'VideoPortReadRegisterUchar', 'VideoPortReadRegisterUlong', 'VideoPortReadRegisterUshort', 'VideoPortScanRom', 'VideoPortSetRegistryParameters', 'VideoPortSetTrappedEmulatorPorts', 'VideoPortStallExecution', 'VideoPortSynchronizeExecution', 'VideoPortUnmapMemory', 'VideoPortVerifyAccessRanges', 'VideoPortWritePortBufferUchar', 'VideoPortWritePortBufferUlong', 'VideoPortWritePortBufferUshort', 'VideoPortWritePortUchar', 'VideoPortWritePortUlong', 'VideoPortWritePortUshort', 'VideoPortWriteRegisterBufferUchar', 'VideoPortWriteRegisterBufferUlong', 'VideoPortWriteRegisterBufferUshort', 'VideoPortWriteRegisterUchar', 'VideoPortWriteRegisterUlong', 'VideoPortWriteRegisterUshort', 'VideoPortZeroMemory'])
# NTOSKRNL.EXE imports checked against NT 3.1 (add new ones only after checking)
NT31_NTOSKRNL = {"IoGetCurrentProcess", "MmIsAddressValid", "ZwOpenKey", "ZwSetValueKey", "ZwClose",
                 "ExAllocatePool", "ExFreePool", "MmMapIoSpace", "MmUnmapIoSpace"}  # checked against NT 3.1 NTOSKRNL.EXE

PCI_IMPORTS = {'VideoPortGetBusData', 'VideoPortSetBusData'}

def main(p, pnp):
    d = open(p, 'rb').read()
    pe = struct.unpack_from('<I', d, 0x3c)[0]
    opt = pe + 24
    dd = opt + 96
    nsec = struct.unpack_from('<H', d, pe + 6)[0]
    sopt = struct.unpack_from('<H', d, pe + 20)[0]
    secs = []
    for i in range(nsec):
        o = pe + 24 + sopt + i * 40
        vs, va, rs, ra = struct.unpack_from('<IIII', d, o + 8)
        secs.append((va, max(vs, rs), ra))
    def r(rva):
        for va, sz, ra in secs:
            if va <= rva < va + sz:
                return rva - va + ra
        raise ValueError(hex(rva))
    def cstr(o):
        return d[o:d.index(b'\0', o)].decode()
    io = r(struct.unpack_from('<I', d, dd + 8)[0])
    bad = []
    required = PCI_IMPORTS.copy() if pnp else set()
    while True:
        oft, ts, fc, name, ft = struct.unpack_from('<IIIII', d, io)
        if not name:
            break
        dll = cstr(r(name)).lower()
        allow = NT31_VIDEOPRT if dll == 'videoprt.sys' else NT31_NTOSKRNL if dll == 'ntoskrnl.exe' else set()
        t = r(oft or ft)
        while True:
            v = struct.unpack_from('<I', d, t)[0]
            if not v:
                break
            fn = '#%d' % (v & 0xffff) if v & 0x80000000 else cstr(r(v) + 2)
            if pnp and dll == 'videoprt.sys' and fn in PCI_IMPORTS:
                required.discard(fn)
            elif fn not in allow:
                bad.append(dll + '!' + fn)
            t += 4
        io += 20
    if bad:
        sys.exit('%s: unexpected imports: %s' % (p, ', '.join(bad)))
    if required:
        sys.exit('%s: missing PnP imports: %s' % (p, ', '.join(sorted(required))))

if len(sys.argv) == 2:
    main(sys.argv[1], False)
elif len(sys.argv) == 3 and sys.argv[1] == '--pnp':
    main(sys.argv[2], True)
else:
    sys.exit('usage: chkimp.py [--pnp] miniport.sys')
