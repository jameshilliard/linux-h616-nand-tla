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
    p.add_argument("--require-subpage-alignment", action="store_true",
                   help="require and exercise the raw NAND and OneNAND admission check")
    opts = p.parse_args()
    root = opts.kernel
    paths = {"mtd.h": "include/linux/mtd/mtd.h", "mtd-abi.h": "include/uapi/mtd/mtd-abi.h",
             "docg3.c": "drivers/mtd/devices/docg3.c", "docg3.h": "drivers/mtd/devices/docg3.h",
             "onenand.c": "drivers/mtd/nand/onenand/onenand_base.c",
             "nand_base.c": "drivers/mtd/nand/raw/nand_base.c"}
    paths.update({n: "drivers/mtd/"+n for n in ("mtdcore.c","mtdcore.h","mtdchar.c","mtdconcat.c")})
    src = {n:(root/path).read_text() for n,path in paths.items()}
    write_valid = "mtd->master.oob_write_valid = doc_oob_write_valid;" in src["docg3.c"]
    assert write_valid or "mtdchar_oob_tail_valid(" in src["mtdchar.c"], "requires provider preflight"
    assert "docg3->oob_write_ofs = -1;" in src["docg3.c"].split("mtd->writebufsize =")[-1]
    functions = source_functions(src["mtdchar.c"], src["mtdcore.c"], src)
    aligned = "mtd_oob_write_subpage_aligned(" in src["mtd.h"]
    if opts.require_subpage_alignment and not aligned:
        p.error("kernel lacks the subpage write admission check")
    if aligned:
        for driver in ("onenand.c", "nand_base.c"):
            assert "mtd->master.oob_write_valid = mtd_oob_write_subpage_aligned;" in src[driver]
        functions["mtd.h"].append("mtd_oob_write_subpage_aligned")
    functions["mtdcore.c"] += ["mtd_ooblayout_free","mtd_ooblayout_find_region","mtd_ooblayout_get_bytes",
                               "mtd_ooblayout_get_databytes","mtd_ooblayout_set_bytes",
                               "mtd_ooblayout_set_databytes","mtd_read_oob_std","mtd_write_oob_std",
                               "mtd_read_oob","mtd_write_oob"]
    spans = "mtdchar_prepare_chunk(" in src["mtdchar.c"]
    split_bch = "u8 *buf, u8 *oob, u8 *hwecc" in src["docg3.c"]
    functions.update({"mtdconcat.c":(["concat_oob_device", "concat_read_oob"] if spans else
                                     ["concat_oob_write_region"]) + ["concat_write_oob"],
                      "docg3.c":["docg3_ooblayout_free","calc_block_sector"] +
                                (["doc_oob_mode_valid"] if "doc_oob_mode_valid(" in src["docg3.c"] else []) +
                                (["doc_ecc_bch_fix_data"] if split_bch else []) + ["doc_read_oob"] +
                                (["doc_guess_autoecc"] if "doc_guess_autoecc(" in src["docg3.c"] else []) +
                                ["doc_fill_autooob"] +
                                (["doc_oob_write_valid"] if write_valid else []) +
                                ["doc_backup_oob","doc_write_oob"],
                      "onenand.c":[("onenand_transfer_oob" if "onenand_transfer_oob(" in src["onenand.c"]
                                    else "onenand_transfer_auto_oob"), "onenand_read_oob_nolock",
                                   "onenand_read_ops_nolock","onenand_mlc_read_ops_nolock",
                                   "onenand_fill_auto_oob","onenand_write_ops_nolock",
                                   "onenand_write_oob_nolock","onenand_default_block_markbad"]})
    if aligned:
        functions["onenand.c"].append("onenand_write_oob")
    kernel, _, hashes = bodies(src, functions)
    if aligned:
        raw, _, raw_hashes = bodies(src, {"nand_base.c": [
            "nand_fill_oob", "nand_do_write_oob", "nand_do_write_ops", "nand_write_oob"]})
        align_macro = next(l for l in src["nand_base.c"].splitlines() if l.startswith("#define NOTALIGNED("))
        kernel += "\n" + (HERE/"tests/mtdchar_raw_write.h").read_text()
        kernel += "\n#undef NOTALIGNED\n" + align_macro + "\n" + raw
        hashes.update(raw_hashes)
    h = src["docg3.h"]
    constants = h[h.index("#define DOC_ADDR_PAGE_MASK"):h.index("#define DOC_CHIPID_G3")]
    constants += "\n".join(l for l in h.splitlines() if l.startswith("#define DOC_ECCCONF1_"))
    unit = "\n".join(((HERE/"tests/mtdchar_env.h").read_text(), constants,
                      (HERE/"tests/mtdchar_provider_env.h").read_text(),
                      next(l for l in src["onenand.c"].splitlines() if l.startswith("#define NOTALIGNED(")),
                      kernel,
                      (HERE/"tests/mtdchar_providers.c").read_text()))
    check("mtdchar-providers", {"check.c":unit,"mtd-abi.h":src["mtd-abi.h"]}, hashes,
          cc=opts.cc, flags=["-DCHECK_MEMBER_SPANS="+str(int(spans)),
                             "-DCHECK_WRITE_VALID="+str(int(write_valid)),
                             "-DCHECK_SPLIT_BCH="+str(int(split_bch)),
                             "-DCHECK_SUBPAGE_ALIGNMENT="+str(int(aligned))],
          expected="durable write, retry, concat and no-progress checks passed",
          limits=["Spare bytes tagged by physical page and column, not physical flash.",
                  "OneNAND uses a synthetic free layout, single-page data loads and healthy ready status.",
                  "DiskOnChip hardware I/O, ECC engine, mutex scheduling and user copy are shims.",
                  "Raw NAND uses the actual write and OOB loops with a page-program recorder."])


if __name__ == "__main__":
    main()
