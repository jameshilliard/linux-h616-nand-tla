/* SPDX-License-Identifier: GPL-2.0-only */
/* Register bank contents, independent byte oracle and call recorder. */
static _Alignas(16) u8 regs[ONENAND_SPARERAM + 256];
static u8 saved[3][128], scratch[128], page[4096], data[8192];
static unsigned reads, writes, starts, stops, win_start, win_end;
static bool synchronous, sync_active;

static unsigned short bus_word(void *ptr)
{
	size_t off = (u8 *)ptr - regs;
	assert(!(off & 1) && off >= win_start && off + 2 <= win_end);
	return regs[off] | (regs[off+1] << 8);
}

static void mmcontrol(struct mtd_info *m, int value)
{
	assert(value == 0 || value == ONENAND_SYS_CFG1_SYNC_READ);
	assert(sync_active != !!value);
	sync_active = !!value;
	if (value) ++starts; else ++stops;
}

static int bus_read(struct mtd_info *m, int area, u8 *dst, int col, size_t len)
{
	struct onenand_chip *c = m->priv;
	unsigned width = area == ONENAND_SPARERAM ? m->oobsize : m->writesize;
	win_start = area + width*c->bufferram_index;
	win_end = win_start + width;
	assert(col >= 0 && col+len <= width);
	if (area == ONENAND_SPARERAM) {
		assert(len && !(col & 1));
		++reads;
	}
	int ret = synchronous ? onenand_sync_read_bufferram(m,area,dst,col,len) :
				onenand_read_bufferram(m,area,dst,col,len);
	assert(!sync_active);
	return ret;
}

static int bus_write(struct mtd_info *m, int area, const u8 *src, int col, size_t len)
{
	if (area == ONENAND_SPARERAM) {
		assert(!col && len == m->oobsize && writes < 3);
		memcpy(saved[writes++],src,len);
	}
	return 0;
}

static unsigned physical(unsigned kind, unsigned i)
{
	if (kind < 2) {
		const unsigned lanes[] = {2,3,4,14,15};
		return (i/5)*32 + lanes[i%5];
	}
	unsigned group = kind == 2 ? 3 : 4;
	return (i/group)*16 + 2 + i%group;
}

static u8 tag(unsigned bank, unsigned col) { return (bank*71 + col) % 251; }

int main(void)
{
	int (*const paths[])(struct mtd_info *, loff_t, struct mtd_oob_ops *) = {
		onenand_read_oob_nolock, onenand_read_ops_nolock, onenand_mlc_read_ops_nolock
	};
	struct mtd_ooblayout_ops layout[] = {
		{.free=onenand_ooblayout_32_64_free}, {.free=onenand_ooblayout_32_64_free},
		{.free=onenand_ooblayout_128_free}, {.free=flexonenand_ooblayout_free},
	};
	const unsigned width[] = {32,64,128,128}, avail[] = {5,10,24,32};
	struct onenand_chip chip = {.base=regs, .read_word=bus_word, .mmcontrol=mmcontrol,
		.command=cmd, .wait=ready, .read_bufferram=bus_read, .write_bufferram=bus_write,
		.subpagesize=512, .oob_buf=scratch, .page_buf=page};
	struct mtd_info m = {.priv=&chip, .size=1<<20};
	u8 out[132];
	unsigned cases=0, empty=0;
	for (unsigned k=0; k<4; ++k) {
		m.writesize=chip.writesize=width[k]*32;
		m.oobsize=width[k]; m.oobavail=avail[k]; m.ooblayout=&layout[k];
		for (unsigned b=0;b<2;++b)
			for (unsigned i=0;i<m.oobsize;++i)
				regs[ONENAND_SPARERAM+b*m.oobsize+i]=tag(b,i);
		for (unsigned bank=0;bank<2;++bank)
		for (unsigned sync=0;sync<2;++sync)
		for (unsigned mode=MTD_OPS_PLACE_OOB;mode<=MTD_OPS_AUTO_OOB;++mode) {
			chip.bufferram_index=bank; synchronous=sync;
			unsigned cap = mode == MTD_OPS_AUTO_OOB ? avail[k] : width[k];
			for (unsigned p=0;p<3;++p) {
				for (unsigned col=0;col<cap;++col)
				for (unsigned n=1;n<=cap-col;++n) {
					struct mtd_oob_ops o={.mode=mode,.oobbuf=out+1,.ooboffs=col,.ooblen=n,
						.datbuf=p ? data : NULL,.len=p ? 2u : 0u};
					unsigned before=reads;
					memset(out,0xbe,sizeof(out));
					assert(paths[p](&m,2,&o)==0 && o.retlen==o.len && o.oobretlen==n);
					assert(reads==before+1 && out[0]==0xbe && out[n+1]==0xbe);
					for (unsigned i=0;i<n;++i)
						assert(out[i+1]==tag(bank, mode==MTD_OPS_AUTO_OOB ?
								   physical(k,col+i) : col+i));
					++cases;
				}
				if (p) {
					struct mtd_oob_ops o={.mode=mode,.oobbuf=out,.ooboffs=UINT32_MAX,
						.datbuf=data,.len=m.writesize*2};
					unsigned before=reads;
					memset(out,0xbe,sizeof(out));
					memset(scratch,0xa5,sizeof(scratch));
					assert(!paths[p](&m,0,&o) && o.retlen==o.len && !o.oobretlen);
					assert(reads==before && out[0]==0xbe);
					writes=0;
					assert(!onenand_write_ops_nolock(&m,0,&o));
					assert(writes==2 && o.retlen==o.len && !o.oobretlen);
					for (unsigned i=0;i<m.oobsize;i++)
						assert(saved[0][i]==0xff && saved[1][i]==0xff && scratch[i]==0xa5);
					/* A nonempty OOB stream can also finish before the main data. */
					o.ooboffs=cap-1; o.ooblen=1; writes=0;
					assert(!paths[p](&m,0,&o) && reads==before+1 && o.oobretlen==1);
					out[0]=0x35;
					assert(!onenand_write_ops_nolock(&m,0,&o) && writes==2 && o.oobretlen==1);
					unsigned lane = mode==MTD_OPS_AUTO_OOB ? physical(k,cap-1) : cap-1;
					for (unsigned i=0;i<m.oobsize;i++)
						assert(saved[0][i]==(i==lane ? 0x35 : 0xff) && saved[1][i]==0xff);
					++empty;
				}
			}
			/* Flex-OneNAND also passes the internal scratch buffer as a full PLACE destination. */
			struct mtd_oob_ops full={.mode=MTD_OPS_PLACE_OOB,.oobbuf=scratch,.ooblen=m.oobsize};
			assert(!onenand_read_oob_nolock(&m,0,&full) && full.oobretlen==m.oobsize);
			for (unsigned i=0;i<m.oobsize;i++) assert(scratch[i]==tag(bank,i));
		}
	}
	assert(starts && starts==stops);
	printf("%u byte-range reads; %u empty/exhausted read-write cases: OneNAND spare checks passed\n",
	       cases,empty);
}
