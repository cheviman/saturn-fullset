"""
Name:         damage.py
Description:  A copy of a file with its last byte changed (#1138): programs_refused's DAMAGED.PRG
Version:      0.1.0
Created:      28-12-2026
Modified:     28-12-2026
Author:       Sebastian Toyos
"""

import sys
from pathlib import Path

data = bytearray(Path(sys.argv[1]).read_bytes())
data[-1] ^= 0xFF
Path(sys.argv[2]).write_bytes(data)
