"""
    Name:         sjis_table.py
    Description:  Writes sjis_table.inc, the two-byte characters of Windows code page 932 as Unicode code points, for
                  satasset's Shift-JIS files (sjis.c, #696).
    Version:      0.1.0
    Created:      24-12-2026
    Modified:     24-12-2026
    Author:       Sebastian Toyos

    The mapping is the one Python's own cp932 codec has (Windows code page 932, the "Shift_JIS" of the tools that
    write such files; docs/decisions.md says why it is that one). Run it only to write the table again:

        py tools/asset/sjis_table.py
"""

import os

LEADS = list(range(0x81, 0xA0)) + list(range(0xE0, 0xFD))
TRAIL_FIRST = 0x40
TRAIL_LAST = 0xFC
PER_LINE = 12


def main():
	out = ["// Written by sjis_table.py: code page 932's characters by lead byte (0x81 to 0x9F, 0xE0 to 0xFC) and trail",
		"// byte (0x40 to 0xFC), as Unicode code points; 0 where the code page has none."]
	for lead in LEADS:
		row = []
		for trail in range(TRAIL_FIRST, TRAIL_LAST + 1):
			try:
				row.append(ord(bytes((lead, trail)).decode("cp932")))
			except (UnicodeDecodeError, TypeError):
				row.append(0)
		if not any(row):
			out.append("{ 0 }, // 0x%02X" % lead)
			continue
		out.append("{ // 0x%02X" % lead)
		for i in range(0, len(row), PER_LINE):
			out.append("\t" + " ".join("0x%04X," % v for v in row[i:i + PER_LINE]))
		out.append("},")
	path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sjis_table.inc")
	with open(path, "w", encoding="ascii", newline="\n") as f:
		f.write("\n".join(out) + "\n")


if __name__ == "__main__":
	main()
