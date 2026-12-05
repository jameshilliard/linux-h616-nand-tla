#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check the standalone OneNAND OOB fixes against word-addressed RAM."""
import argparse
from pathlib import Path
import subprocess

from boundary_common import HERE, bodies, check


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--kernel", required=True, type=Path)
    parser.add_argument("--revision", help="read committed sources without checking them out")
    parser.add_argument("--cc", default="gcc")
    args = parser.parse_args()
    paths = {"one": "drivers/mtd/nand/onenand/onenand_base.c",
             "core": "drivers/mtd/mtdcore.c", "abi": "include/uapi/mtd/mtd-abi.h",
             "one.h": "include/linux/mtd/onenand.h", "regs": "include/linux/mtd/onenand_regs.h",
             "doc": "drivers/mtd/devices/docg3.h"}
    src = {name: (subprocess.check_output(["git", "-C", str(args.kernel), "show",
                                           f"{args.revision}:{path}"], text=True)
                  if args.revision else (args.kernel / path).read_text()) for name, path in paths.items()}
    transfer = "onenand_transfer_oob" if "onenand_transfer_oob(" in src["one"] else "onenand_transfer_auto_oob"
    source, _, hashes = bodies(src, {"core": ["mtd_ooblayout_free", "mtd_ooblayout_find_region",
                                             "mtd_ooblayout_get_bytes", "mtd_ooblayout_get_databytes",
                                             "mtd_ooblayout_set_bytes", "mtd_ooblayout_set_databytes"],
                                    "one": ["onenand_ooblayout_32_64_free", "onenand_ooblayout_128_free",
                                            "flexonenand_ooblayout_free", "onenand_bufferram_offset",
                                            "onenand_read_bufferram", "onenand_sync_read_bufferram",
                                            transfer, "onenand_read_oob_nolock", "onenand_read_ops_nolock",
                                            "onenand_mlc_read_ops_nolock", "onenand_fill_auto_oob",
                                            "onenand_write_ops_nolock"]})
    doc = src["doc"]
    constants = doc[doc.index("#define DOC_ADDR_PAGE_MASK"):doc.index("#define DOC_CHIPID_G3")]
    defs = [line for name in ("one.h", "regs", "one") for line in src[name].splitlines()
            if line.startswith(("#define ONENAND_CHECK_BYTE_ACCESS(", "#define ONENAND_CURRENT_BUFFERRAM(",
                                "#define ONENAND_SYS_CFG1_SYNC_READ", "#define NOTALIGNED("))]
    start = src["one"].index("static const unsigned char ffchars[]")
    ff = src["one"][start:src["one"].index("};", start)+2]
    tests = HERE / "tests"
    unit = "\n".join([(tests / "mtdchar_env.h").read_text(), constants,
                      (tests / "mtdchar_provider_env.h").read_text(), *defs, ff, source,
                      (tests / "onenand_spare.c").read_text()])
    check("onenand-spare", {"check.c": unit, "mtd-abi.h": src["abi"]}, hashes, cc=args.cc,
          flags=["-DCHECK_ONENAND_SPARE=1"], expected="OneNAND spare checks passed",
          limits=["Selected physical BufferRAM bank represented by tagged RAM; no hardware timing.",
                  "Read commands and page programming are recorded, not executed on flash."])


if __name__ == "__main__":
    main()
