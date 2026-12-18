#!/usr/bin/env python3
"""
Name:         zip_date_test.py
Description:  The test for package.py's zip dates (#886). A zip entry's DOS date has no zone, and the unzipper reads
              it as local time. The test reads the dates make_archive writes in every zone from UTC-12 to UTC+14 and
              checks that none is past the commit. It also checks that the same stage still gives the same zip, byte
              for byte. Its control reads the date the zip had before #886 at UTC-3, where the Sandbox run failed,
              and the check must find it in the future.
Version:      0.1.0
Created:      18-12-2026
Modified:     18-12-2026
Author:       Sebastian Toyos

    py tools/package/tests/zip_date_test.py

Prints PASS or FAIL per check and exits 1 if any fails.
"""

import datetime
import sys
import tempfile
import zipfile
from pathlib import Path

REPO = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(REPO / "tools/package"))
from package import make_archive, zip_date

# e8c6cb64's commit time (git log -1 --format=%ct): its Windows zip failed in the Sandbox at ~10:00 UTC-3 (#886).
COMMIT_TIME = 1797596598
# Civil time zones run from UTC-12 (Etc/GMT+12) to UTC+14 (Line Islands); every whole hour between is tested.
WESTMOST_OFFSET_HOURS = -12
EASTMOST_OFFSET_HOURS = 14
# Where the failure was seen: Argentina, UTC-3.
SEEN_OFFSET_HOURS = -3

failures = 0


def check(name, ok, detail=""):
	global failures
	print(f"{'PASS' if ok else 'FAIL'} {name}{': ' + detail if detail else ''}")
	if not ok:
		failures += 1


def instant(date_time, offset_hours):
	"""The moment a DOS date means to an unzipper whose local time is UTC+offset_hours."""
	zone = datetime.timezone(datetime.timedelta(hours=offset_hours))
	return datetime.datetime(*date_time, tzinfo=zone).timestamp()


def latest_reading(date_time):
	"""The latest moment the date means in any zone, and the zone that reads it so."""
	return max((instant(date_time, h), h) for h in range(WESTMOST_OFFSET_HOURS, EASTMOST_OFFSET_HOURS + 1))


# 1. The date make_archive writes is never past the commit, in any zone.
with tempfile.TemporaryDirectory() as tmp:
	stage = Path(tmp) / "janus-0.1.0-windows-x64"
	(stage / "share/janus/cmake").mkdir(parents=True)
	(stage / "share/janus/cmake/JanusConfig.cmake").write_text("# a file\n", newline="\n")
	(stage / "bin").mkdir()
	(stage / "bin/janus.exe").write_bytes(b"MZ")
	zips = [Path(tmp) / "a.zip", Path(tmp) / "b.zip"]
	for z in zips:
		make_archive(stage, z, "zip", COMMIT_TIME)
	with zipfile.ZipFile(zips[0]) as z:
		dates = {info.date_time for info in z.infolist()}
	check("every entry has one date", len(dates) == 1, str(sorted(dates)))
	date = dates.pop()
	latest, zone = latest_reading(date)
	check("no zone reads the zip's date past the commit", latest <= COMMIT_TIME,
		f"latest reading UTC{zone:+d} is {latest - COMMIT_TIME:+.0f} s from the commit")
	check("the westmost zone reads the commit's time itself", instant(date, WESTMOST_OFFSET_HOURS) == COMMIT_TIME)
	check("zip_date is what make_archive writes", date == zip_date(COMMIT_TIME))
	# 2. Reproducible: the same stage gives the same bytes.
	check("the same stage gives the same zip", zips[0].read_bytes() == zips[1].read_bytes())

# Control: the date before #886 (the commit's UTC wall time), read where the failure was seen, is in the future.
old = datetime.datetime.fromtimestamp(COMMIT_TIME, datetime.timezone.utc).timetuple()[:6]
ahead = instant(old, SEEN_OFFSET_HOURS) - COMMIT_TIME
check("control: the old date read at UTC-3 is past the commit (the check can fail)", ahead > 0, f"{ahead:+.0f} s")

sys.exit(1 if failures else 0)
