#!/usr/bin/env python3
"""Fetch pinned public-domain SQLite source; no SDK or user data is downloaded."""
from pathlib import Path
from urllib.request import urlopen
from zipfile import ZipFile
import hashlib

VERSION = "3450100"
SHA256 = "5592243caf28b2cdef41e6ab58d25d653dfc53deded8450eb66072c929f030c4"
ROOT = Path(__file__).resolve().parents[1]
CACHE = ROOT / "work" / ("sqlite-amalgamation-" + VERSION + ".zip")
if not CACHE.is_file():
    CACHE.parent.mkdir(parents=True, exist_ok=True)
    with urlopen("https://www.sqlite.org/2024/" + CACHE.name, timeout=60) as response:
        payload = response.read()
    if hashlib.sha256(payload).hexdigest() != SHA256:
        raise SystemExit("SQLite archive checksum mismatch")
    CACHE.write_bytes(payload)
if hashlib.sha256(CACHE.read_bytes()).hexdigest() != SHA256:
    raise SystemExit("Cached SQLite archive checksum mismatch; remove it and retry")
(ROOT / "vendor").mkdir(exist_ok=True)
with ZipFile(CACHE) as archive:
    for name in ("sqlite3.c", "sqlite3.h"):
        (ROOT / "vendor" / name).write_bytes(archive.read("sqlite-amalgamation-" + VERSION + "/" + name))
print("SQLite 3.45.1 source ready (archive SHA-256 verified)")
