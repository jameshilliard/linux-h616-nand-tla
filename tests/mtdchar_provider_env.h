/* SPDX-License-Identifier: GPL-2.0-only */
typedef unsigned char u8;
#define __aligned(n) __attribute__((aligned(n)))
#define unlikely(x) (x)
#define likely(x) (x)
#define ENOTSUPP EOPNOTSUPP
#define pr_debug(...) ((void)0)
#define printk(...) ((void)0)
#define cond_resched() ((void)0)
#define ledtrig_mtd_activity() ((void)0)
#define mtd_update_ecc_stats(m,p,s) ((void)(s))
#define mtd_io_emulated_slc(m,f,r,o) (abort(), -1)
struct mtd_oob_region { unsigned int offset, length; };
struct mtd_ooblayout_ops {
	int (*free)(struct mtd_info *, int, struct mtd_oob_region *);
};
struct mtd_concat { struct mtd_info mtd; int num_subdev; struct mtd_info *subdev[3]; };
#define CONCAT(m) ((struct mtd_concat *)(m))
struct docg3 {
	int reliable, oob_autoecc;
	struct { int lock, bch; } *cascade;
	loff_t oob_write_ofs;
	u8 oob_write_buf[DOC_LAYOUT_OOB_SIZE];
};
static unsigned row, col, lock_depth, programs, io_calls;
static bool fail_program;
static int programmed_mode;
static u8 last_program[DOC_LAYOUT_OOB_SIZE];
static u8 spare_at(unsigned page, unsigned byte) { return (page*31+byte)%251; }
#define doc_dbg(...) ((void)0)
#define mutex_lock(p) assert(lock_depth++ == 0)
#define mutex_unlock(p) assert(lock_depth-- == 1)
#define doc_read_page_ecc_init(d,n) 0
#define doc_get_bch_hw_ecc(d,b) memset(b,0,DOC_ECC_BCH_SIZE)
#if CHECK_SPLIT_BCH
static int ecc_row = -1, uncorrectable_row = -1, ecc_count, ecc_positions[DOC_ECC_BCH_T];
#define doc_register_readb(d,r) ((int)row == ecc_row || (int)row == uncorrectable_row ? DOC_ECCCONF1_BCH_SYNDROM_ERR | DOC_ECCCONF1_PAGE_IS_WRITTEN : 0)
#define BIT(n) (1U << (n))
#define BUG_ON(p) assert(!(p))
static u8 bitrev8(u8 b) {
	u8 v=0;
	for (unsigned i=0;i<8;i++) v=(v<<1)|((b>>i)&1);
	return v;
}
static int bch_decode(int ctx, void *data, unsigned bytes, void *recv, u8 *ecc,
		      void *syn, int *positions) {
	assert(bytes == DOC_ECC_BCH_COVERED_BYTES);
	if ((int)row == uncorrectable_row) return -EBADMSG;
	if (ecc_count>0) memcpy(positions,ecc_positions,ecc_count*sizeof(*positions));
	return ecc_count;
}
#else
#define doc_register_readb(d,r) 0
#define doc_ecc_bch_fix_data(d,b,h) 0
#endif
#define doc_read_page_finish(d) ((void)0)
#define is_prot_seq_error(d) 0
#define doc_set_device_id(d,n) ((void)0)
static int doc_read_page_prepare(struct docg3 *d, int b0, int b1, int pg, int ofs)
{
	assert(lock_depth == 1);
	io_calls++;
	row = b0 * DOC_LAYOUT_PAGES_PER_BLOCK + pg * DOC_LAYOUT_NBPLANES + (ofs != 0);
	col = 0;
	return 0;
}
static int doc_read_page_getbytes(struct docg3 *d, unsigned n, u8 *buf, int a, int b)
{
	assert(col+n <= DOC_LAYOUT_PAGE_OOB_SIZE);
	for (unsigned i=0; i<n; ++i, ++col)
		if (buf) buf[i] = col<512 ? row : spare_at(row,col-512);
	return n;
}
static int doc_write_page(struct docg3 *d, loff_t a, const u8 *data, const u8 *oob, int ecc)
{
	assert(lock_depth == 1);
	if (fail_program) return -EIO;
	programs++;
	memcpy(last_program, oob, sizeof(last_program));
	programmed_mode = ecc;
	return 0;
}
struct bbm_info { u8 *bbt; };
struct onenand_chip {
	u8 *oob_buf, *base, *page_buf;
	int writesize, chipsize, badblockpos, subpagesize, ongoing;
#ifdef CHECK_ONENAND_SPARE
	int bufferram_index;
	unsigned short (*read_word)(void *);
	void (*mmcontrol)(struct mtd_info *, int);
#endif
	struct bbm_info *bbm;
	int (*command)(struct mtd_info *, int, loff_t, size_t);
	int (*wait)(struct mtd_info *, int);
	int (*read_bufferram)(struct mtd_info *, int, u8 *, int, size_t);
	int (*write_bufferram)(struct mtd_info *, int, const u8 *, int, size_t);
	void (*write_word)(unsigned int, void *);
};
#ifdef CHECK_ONENAND_SPARE
#define __iomem
#define ONENAND_SPARERAM 8192
#define ONENAND_DATARAM 0
#else
#define ONENAND_SPARERAM 1
#define ONENAND_DATARAM 2
#endif
#define ONENAND_CMD_READ 3
#define ONENAND_CMD_READOOB 4
#define ONENAND_CMD_BUFFERRAM 5
#define ONENAND_CMD_PROG 6
#define ONENAND_CMD_PROGOOB 7
#define ONENAND_CMD_2X_CACHE_PROG 8
#define ONENAND_IS_2PLANE(chip) (false)
#define ONENAND_IS_CACHE_PROGRAM(chip) (false)
#define ONENAND_SET_BUFFERRAM1(chip) ((void)0)
#define onenand_invalidate_bufferram(m,from,len) ((void)0)
#define onenand_verify_oob(m,buf,to) 0
#define onenand_verify(m,buf,to,len) 0
#define onenand_get_device(m,state) ((void)0)
#define onenand_release_device(m) ((void)0)
#define onenand_block(chip,addr) ((int)((addr)/4096))
#define FL_WRITING 1
#ifndef CHECK_ONENAND_SPARE
static const u8 ffchars[64] = { [0 ... 63] = 0xff };
#endif
static u8 one_spare[64], one_programmed[64];
static unsigned one_page, one_programs;
#define ONENAND_IS_4KB_PAGE(chip) (false)
#define ONENAND_IS_DDP(chip) (false)
#define ONENAND_SET_PREV_BUFFERRAM(chip) ((void)0)
#define ONENAND_SET_NEXT_BUFFERRAM(chip) ((void)0)
#define ONENAND_DDP_CHIP0 0
#define ONENAND_DDP_CHIP1 1
#define ONENAND_REG_START_ADDRESS2 0
#define FL_READING 0
#define onenand_recover_lsb(m,from,ret) (ret)
#define onenand_update_bufferram(m,from,valid) ((void)(from), (void)(valid))
static int onenand_check_bufferram(struct mtd_info *m, loff_t from)
{
	row = from / m->writesize;
	return 1;
}
static int cmd(struct mtd_info *m, int opcode, loff_t at, size_t n)
{
	row = at / m->writesize;
	io_calls++;
	if (opcode == ONENAND_CMD_PROG || opcode == ONENAND_CMD_PROGOOB) {
		memcpy(one_programmed, one_spare, sizeof(one_spare));
		one_page = row;
		one_programs++;
	}
	return 0;
}
static int ready(struct mtd_info *m, int state) { return 0; }
static int put_buffer(struct mtd_info *m, int area, const u8 *src, int at, size_t n)
{
	assert(!at && n == (area==ONENAND_SPARERAM ? m->oobsize : m->writesize));
	if (area == ONENAND_SPARERAM) {
		assert(n <= sizeof(one_spare));
		memcpy(one_spare, src, n);
	}
	return 0;
}
static int buffer(struct mtd_info *m, int area, u8 *dst, int at, size_t n)
{
	assert(at >= 0 && (size_t)at+n <= (area==ONENAND_SPARERAM ? m->oobsize : m->writesize));
	for (size_t i=0; i<n; ++i)
		dst[i] = area==ONENAND_SPARERAM ? spare_at(row,at+i) : row;
	return 0;
}
