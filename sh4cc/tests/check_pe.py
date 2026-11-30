#!/usr/bin/env python3
"""Check real PE machine type for every Windows artifact."""
from pathlib import Path
import struct
import sys
expected = int(sys.argv[1], 0)
assert len(sys.argv) > 2, 'no executables provided'
for name in sys.argv[2:]:
    data = Path(name).read_bytes()
    assert data[:2] == b'MZ', name
    offset = struct.unpack_from('<I', data, 0x3c)[0]
    assert data[offset:offset + 4] == b'PE\0\0', name
    machine = struct.unpack_from('<H', data, offset + 4)[0]
    assert machine == expected, (name, hex(machine), hex(expected))
    print(name, hex(machine))
