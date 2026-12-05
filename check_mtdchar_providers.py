#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Exercise the candidate's real partition, ioctl and provider code using tagged RAM pages."""
import argparse
from pathlib import Path
from boundary_common import HERE, bodies, check
from run_mtdchar import source_functions


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--kernel", type=Path, required=True)
    p.add_argument("--cc", default="gcc")
    opts = p.parse_args()
    root = opts.kernel
    paths = {"mtd.h": "include/linux/mtd/mtd.h", "mtd-abi.h": "include/uapi/mtd/mtd-abi.h",
             "docg3.c": "drivers/mtd/devices/docg3.c", "docg3.h": "drivers/mtd/devices/docg3.h",
             "onenand.c": "drivers/mtd/nand/onenand/onenand_base.c"}
    paths.update({n: "drivers/mtd/"+n for n in ("mtdcore.c","mtdcore.h","mtdchar.c","mtdconcat.c")})
    src = {n:(root/path).read_text() for n,path in paths.items()}
    write_valid = "mtd->master.oob_write_valid = doc_oob_write_valid;" in src["docg3.c"]
    assert write_valid or "mtdchar_oob_tail_valid(" in src["mtdchar.c"], "requires provider preflight"
    assert "docg3->oob_write_ofs = -1;" in src["docg3.c"].split("mtd->writebufsize =")[-1]
    functions = source_functions(src["mtdchar.c"], src["mtdcore.c"], src)
    functions["mtdcore.c"] += ["mtd_ooblayout_free","mtd_ooblayout_find_region","mtd_ooblayout_get_bytes",
                               "mtd_ooblayout_get_databytes","mtd_ooblayout_set_bytes",
                               "mtd_ooblayout_set_databytes","mtd_read_oob_std","mtd_write_oob_std",
                               "mtd_read_oob","mtd_write_oob"]
    spans = "mtdchar_prepare_chunk(" in src["mtdchar.c"]
    split_bch = "u8 *buf, u8 *oob, u8 *hwecc" in src["docg3.c"]
    functions.update({"mtdconcat.c":(["concat_oob_device", "concat_read_oob"] if spans else
                                     ["concat_oob_write_region"]) + ["concat_write_oob"],
                      "docg3.c":["docg3_ooblayout_free","calc_block_sector"] +
                                (["doc_ecc_bch_fix_data"] if split_bch else []) + ["doc_read_oob"] +
                                (["doc_guess_autoecc"] if "doc_guess_autoecc(" in src["docg3.c"] else []) +
                                ["doc_fill_autooob"] +
                                (["doc_oob_write_valid"] if write_valid else []) +
                                ["doc_backup_oob","doc_write_oob"],
                      "onenand.c":["onenand_transfer_auto_oob","onenand_read_oob_nolock",
                                   "onenand_read_ops_nolock","onenand_mlc_read_ops_nolock",
                                   "onenand_fill_auto_oob","onenand_write_ops_nolock",
                                   "onenand_write_oob_nolock","onenand_default_block_markbad"]})
    kernel, _, hashes = bodies(src, functions)
    h = src["docg3.h"]
    constants = h[h.index("#define DOC_ADDR_PAGE_MASK"):h.index("#define DOC_CHIPID_G3")]
    constants += "\n".join(l for l in h.splitlines() if l.startswith("#define DOC_ECCCONF1_"))
    unit = "\n".join(((HERE/"tests/mtdchar_env.h").read_text(), constants,
                      (HERE/"tests/mtdchar_provider_env.h").read_text(), kernel,
                      (HERE/"tests/mtdchar_providers.c").read_text()))
    check("mtdchar-providers", {"check.c":unit,"mtd-abi.h":src["mtd-abi.h"]}, hashes,
          cc=opts.cc, flags=["-DCHECK_MEMBER_SPANS="+str(int(spans)),
                             "-DCHECK_WRITE_VALID="+str(int(write_valid)),
                             "-DCHECK_SPLIT_BCH="+str(int(split_bch))],
          expected="durable write, retry, concat and no-progress checks passed",
          limits=["Spare bytes tagged by physical page and column, not physical flash.",
                  "OneNAND uses a synthetic free layout, single-page data loads and healthy ready status.",
                  "DiskOnChip hardware I/O, ECC engine, mutex scheduling and user copy are shims."])


if __name__ == "__main__":
    main()
