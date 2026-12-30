#!/usr/bin/env python3
"""Build-time enabler for 802.11 Deauth TX on ESP32-C5 (authorized lab use).

ESP-IDF v5.5.4 ships components/esp_wifi/lib/esp32c5/libnet80211.a with a
raw-frame sanity check that accepts only Beacon, Probe Request/Response and
Action (0xD0) management subtypes; Deauthentication (0xC0) and Open System
Authentication (0xB0) are rejected when passed to esp_wifi_80211_tx():

    E (1385) wifi:unsupport frame type: 0c0
    esp_wifi_80211_tx() -> ESP_ERR_INVALID_ARG

The check in ieee80211_raw_frame_sanity_check() is:
    addi a3, zero, 0xD0     ; "li a3, 0xD0"
    beq  a5, a3, allow      ; if subtype == Action -> accept

This script applies the equivalent of two tiny instruction edits:
    addi a3, zero, 0xB0     ; threshold = 0xB0 (Auth)
    bgeu a5, a3, allow      ; accept mgmt subtypes 0xB0..0xF0
which enables Deauth (0xC0), Auth (0xB0), Action (0xD0) and Action-No-Ack
(0xE0) while leaving Beacon (0x80) and Probe Request/Response (0x40/0x50)
checks untouched.  The community one-byte variant changes 0xD0 to 0xC0
(Deauth only); this variant also enables Auth-flood.

This script patches the *local* SDK library at build time (nothing patched is
stored in this repository or downloaded).  It is intentionally opt-in: run it
explicitly for an authorized research build, e.g.

    python tools/patch_c5_tx.py                 # use $IDF_PATH
    python tools/patch_c5_tx.py --check         # verify the known pattern
    python tools/patch_c5_tx.py --revert        # restore .orig backup
    python tools/patch_c5_tx.py /path/libnet80211.a

The original archive is kept next to it as libnet80211.a.orig.  The patch is
specific to the v5.5.4 ESP32-C5 library layout; the script refuses to touch an
unknown archive (pattern must occur exactly once).
"""
from __future__ import annotations

import argparse
import hashlib
import os
import shutil
import sys
from pathlib import Path

# li a3,0xd0; beq a5,a3,allow  ->  li a3,0xb0; bgeu a5,a3,allow
PATTERN = bytes.fromhex("9306000d638cd702b7060000")
PATCHED = bytes.fromhex("9306000b63fcd702b7060000")


def default_lib() -> Path:
    idf = os.environ.get("IDF_PATH")
    if not idf:
        raise SystemExit("IDF_PATH is not set (source export.sh first) or pass the library path")
    return Path(idf) / "components" / "esp_wifi" / "lib" / "esp32c5" / "libnet80211.a"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("lib", nargs="?", help="path to libnet80211.a (default: $IDF_PATH/components/esp_wifi/lib/esp32c5/libnet80211.a)")
    ap.add_argument("--check", action="store_true", help="only check whether the archive is patchable or already patched")
    ap.add_argument("--revert", action="store_true", help="restore libnet80211.a.orig")
    args = ap.parse_args()

    lib = Path(args.lib) if args.lib else default_lib()
    if not lib.is_file():
        print(f"error: library not found: {lib}", file=sys.stderr)
        return 2
    backup = lib.with_name(lib.name + ".orig")

    if args.revert:
        if not backup.is_file():
            print(f"error: backup not found: {backup}", file=sys.stderr)
            return 2
        shutil.copyfile(backup, lib)
        print(f"reverted {lib} from {backup.name}")
        return 0

    data = lib.read_bytes()
    n_orig = data.count(PATTERN)
    n_patched = data.count(PATCHED)

    if n_patched == 1 and n_orig == 0:
        print(f"already patched: {lib} (sha256 {hashlib.sha256(data).hexdigest()})")
        return 0
    if n_orig != 1 or n_patched != 0:
        print(
            "error: unsupported libnet80211.a layout "
            f"(original pattern x{n_orig}, patched pattern x{n_patched}). "
            "Expected exactly one match for the ESP-IDF v5.5.4 esp32c5 library.",
            file=sys.stderr,
        )
        return 3
    if args.check:
        print(f"patchable: {lib}")
        return 0

    if not backup.exists():
        shutil.copyfile(lib, backup)
    patched = data.replace(PATTERN, PATCHED)
    if patched.count(PATCHED) != 1:
        print("error: post-patch pattern count is not 1; refusing to write", file=sys.stderr)
        return 4
    lib.write_bytes(patched)
    print(f"patched {lib}")
    print(f"  before sha256 {hashlib.sha256(data).hexdigest()}")
    print(f"  after  sha256 {hashlib.sha256(patched).hexdigest()}")
    print(f"  backup {backup}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
