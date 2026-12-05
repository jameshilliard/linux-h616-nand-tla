/* SPDX-License-Identifier: GPL-2.0-only */
/* Controller boundary for the extracted raw NAND write paths. */
struct nand_chip {
	struct mtd_info *mtd;
	unsigned subpagesize, options, buf_align, chip_shift, page_shift, pagemask;
	struct { int page; } pagecache;
	u8 *oob_poi, *data_buf;
	struct {
		int (*write_oob)(struct nand_chip *, int);
		int (*write_oob_raw)(struct nand_chip *, int);
	} ecc;
};
#define nand_to_mtd(chip) ((chip)->mtd)
#define mtd_to_nand(m) ((struct nand_chip *)(m)->priv)
#define nand_get_data_buf(chip) ((chip)->data_buf)
#define nand_region_is_secured(chip,to,len) false
#define nand_select_target(chip,nr) ((void)(nr))
#define nand_deselect_target(chip) ((void)0)
#define nand_get_device(chip) ((void)0)
#define nand_release_device(chip) ((void)0)
#define nand_check_wp(chip) 0
#define nand_reset(chip,nr) 0
#define NAND_USES_DMA 1
#define virt_addr_valid(buf) true
#define pr_notice(...) ((void)0)
#define BUG() abort()
#ifndef BUG_ON
#define BUG_ON(cond) assert(!(cond))
#endif
static unsigned raw_page_programs;
static int nand_write_page(struct nand_chip *chip, uint32_t col, int len,
			   const u8 *buf, int oob, int page, int raw)
{
	assert(len > 0 && col + len <= chip->mtd->writesize);
	assert(page >= 0 && (unsigned)page <= chip->pagemask);
	++raw_page_programs;
	return 0;
}
static int raw_write_spare(struct nand_chip *chip, int page)
{
	assert(page >= 0 && (unsigned)page <= chip->pagemask);
	++raw_page_programs;
	return 0;
}
