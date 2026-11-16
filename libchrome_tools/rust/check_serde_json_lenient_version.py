#!/usr/bin/env python3
# Copyright 2026 The ChromiumOS Authors
# Use of this source code is governed by a BSD-style license that can be
# found in the LICENSE file.

"""Checks that README.chromium and Cargo.toml agree on serde_json_lenient.

The uprev syncs Chromium's README.chromium for serde_json_lenient, which
records the crate version Chromium uses. The crate itself comes from
rust_crates, and libchrome pins it with "=<version>" in the wrapper's
Cargo.toml. A mismatch means that Chromium updated the crate.
"""

import re
import sys

import tomllib


def main(readme, cargo_toml):
    with open(readme, encoding="utf-8") as f:
        version = re.search(r"^Version: (\S+)$", f.read(), re.M).group(1)
    with open(cargo_toml, "rb") as f:
        pin = tomllib.load(f)["dependencies"]["serde_json_lenient"]["version"]
    if pin != f"={version}":
        sys.exit(
            f"{readme} has serde_json_lenient {version}, but {cargo_toml} "
            f"pins {pin}. Update this pin and the one in rust_crates together."
        )


if __name__ == "__main__":
    main(*sys.argv[1:])
