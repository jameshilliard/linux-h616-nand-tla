/* SPDX-License-Identifier: GPL-2.0-only */
static unsigned checks;
static struct mtd_ooblayout_ops layout = { .free = docg3_ooblayout_free };
static struct docg3 doc;
static int zero_read(struct mtd_info *m, loff_t a, struct mtd_oob_ops *ops) { return 0; }
static int zero_write(struct mtd_info *m, loff_t a, struct mtd_oob_ops *ops) { return 0; }
static unsigned raw_programs;
static int raw_program(struct mtd_info *m, loff_t a, struct mtd_oob_ops *ops)
{
	assert(ops->len || ops->ooblen <= 16);
	assert(a < m->size); ++raw_programs;
	ops->retlen=ops->len; ops->oobretlen=ops->ooblen;
	return 0;
}
static unsigned short_calls, short_kind;
static int short_io(struct mtd_info *m, loff_t a, struct mtd_oob_ops *ops)
{
	++short_calls;
	if (short_kind==3) {
		ops->oobretlen=ops->ooblen+1; /* count only; never touch those bytes */
		return 0;
	}
	if (short_kind==2) {
		ops->retlen=ops->len < 512 ? ops->len : 512;
		ops->oobretlen=ops->ooblen < 16 ? ops->ooblen : 16;
	} else {
		ops->oobretlen=1;
	}
	if (ops->retlen) memset(ops->datbuf,0x33,ops->retlen);
	memset(ops->oobbuf,0x66,ops->oobretlen);
	return short_kind==1 ? -EBADMSG : 0;
}
static unsigned lane(unsigned mode, unsigned index)
{
	return mode == MTD_OPS_AUTO_OOB && index == 7 ? 15 : index;
}
static void verify_spare(const u8 *out, unsigned n, unsigned mode, unsigned page, unsigned off)
{
	unsigned avail = mode==MTD_OPS_AUTO_OOB ? 8 : 16;
	for (unsigned j=0; j<n; ++j)
		assert(out[j] == spare_at(page+(off+j)/avail, lane(mode,(off+j)%avail)));
}
static int write_req(struct mtd_info *m, unsigned at, u8 *data, unsigned n, u8 *spare,
		     unsigned o, unsigned mode)
{
	struct mtd_write_req wr = { .start=at, .len=n, .usr_data=(uintptr_t)data,
		.ooblen=o, .usr_oob=(uintptr_t)spare, .mode=mode };
	return mtdchar_write_ioctl(m,&wr);
}
#if CHECK_WRITE_VALID
static bool valid_write(struct mtd_info *m, const struct mtd_write_req *r)
{
	return mtdchar_req_valid(m,r->start,r->len,r->ooblen,r->mode,true);
}
#define valid_range(m,a,o) mtd_oob_range_valid(m,a,o,false)
#else
#define valid_write mtdchar_oob_tail_valid
#define valid_range mtd_oob_range_valid
#endif
#if CHECK_MEMBER_SPANS
static unsigned reads, member_writes, member_write_bytes;
static int first_status, second_status;
static bool count_ecc, counts_without_status;
static int read_member(struct mtd_info *m, loff_t a, struct mtd_oob_ops *o)
{
	unsigned tag=*(unsigned *)m->priv, w=mtd_oobavail(m,o);
	assert(a >= 0 && (u64)a<m->size && o->len<=m->size-a);
	assert(o->ooblen <= (m->size/512-a/512)*w-o->ooboffs);
	for (unsigned i=0;i<o->len;i++) o->datbuf[i]=tag+(a+i)/512;
	for (unsigned i=0;i<o->ooblen;i++)
		o->oobbuf[i]=tag+16*(a/512+(o->ooboffs+i)/w)+(o->ooboffs+i)%w;
	o->retlen=o->len; o->oobretlen=o->ooblen;
	int ret=reads==0 ? first_status : reads==1 ? second_status : 0;
	++reads;
	if (count_ecc && o->stats) {
		o->stats->uncorrectable_errors=(ret==-EBADMSG);
		o->stats->corrected_bitflips=(ret==-EUCLEAN ? 3 : 0);
		o->stats->max_bitflips=(ret==-EUCLEAN ? 2 : 0);
	}
	if (counts_without_status && reads==1 && o->stats) {
		o->stats->uncorrectable_errors=1;
		o->stats->corrected_bitflips=3;
		o->stats->max_bitflips=2;
	}
	return ret;
}
static int program_member(struct mtd_info *m, loff_t a, struct mtd_oob_ops *o)
{
	assert(!o->len && o->ooblen<=mtd_oobavail(m,o));
	for (size_t j=0;j<o->ooblen;j++) assert(o->oobbuf[j]==member_write_bytes+j);
	member_write_bytes+=o->ooblen; ++member_writes; o->oobretlen=o->ooblen;
	return 0;
}
static void check_members(void)
{
	unsigned tags[]={0,128};
	struct mtd_info a={.size=4096,.writesize=512,.erasesize=4096,.oobsize=16,
		.flags=MTD_WRITEABLE,.priv=tags,._read_oob=read_member,._write_oob=program_member,
		.master.oob_write_mode=MTD_OOB_WRITE_PER_PAGE,.master.oob_write_per_page=true}, b=a;
	b.priv=tags+1;
	/* Compute the available bytes independently with wide arithmetic. */
	for (unsigned w=1;w<=1024;w*=2)
	for (unsigned avail=1;avail<12;avail+=5)
	for (unsigned col=0;col<w;col+=w>1 ? w-1 : 1) {
		struct mtd_info big={.size=INT64_MAX,.writesize=w,.oobavail=avail};
		const u64 starts[]={col,(1ULL<<36)+col,(u64)INT64_MAX/2+col};
		size_t lens[]={0,1,avail,UINT32_MAX,SIZE_MAX};
		for (unsigned x=0;x<sizeof(starts)/sizeof(*starts);x++)
		for (unsigned y=0;y<sizeof(lens)/sizeof(*lens);y++)
		for (unsigned off=0;off<=avail;off++) {
			struct mtd_oob_ops op={.mode=MTD_OPS_AUTO_OOB,.ooboffs=off,.ooblen=lens[y]};
			struct mtd_oob_span sp=mtd_oob_span(&big,starts[x]);
			__uint128_t cap=(__uint128_t)(big.size/w-starts[x]/w)*avail;
			cap=off<avail ? cap-off : 0;
			assert(mtd_oob_span_len(&sp,&op)==(cap<lens[y] ? (size_t)cap : lens[y]));
		}
	}
	struct mtd_concat c={.mtd=a,.num_subdev=2,.subdev={&a,&b}};
	c.mtd.size=8192; c.mtd.master.oob_device=concat_oob_device;
	c.mtd._read_oob=concat_read_oob; c.mtd._write_oob=concat_write_oob;
	u8 spare[160],payload[512],src[160];
	for (unsigned j=0;j<sizeof(src);j++) src[j]=j;
	for (unsigned test=0;test<3;test++) {
		a.oobavail=c.mtd.oobavail=(test==2 ? 4 : 8);
		b.oobavail=(test==1 ? 4 : 8);
		unsigned cap=a.oobavail+8*b.oobavail;
		unsigned at=4096-512;
		member_writes=member_write_bytes=0;
		assert(write_req(&c.mtd,at,NULL,0,src,cap+1,MTD_OPS_AUTO_OOB)==-EINVAL);
		assert(!member_writes && !member_write_bytes);
		assert(!write_req(&c.mtd,at,NULL,0,src,cap,MTD_OPS_AUTO_OOB));
		assert(member_writes==9 && member_write_bytes==cap);
		for (unsigned off=0;off<a.oobavail;off++) {
			unsigned n=2*a.oobavail+b.oobavail-off, start=4096-1024;
			struct mtd_oob_ops o={.datbuf=payload,.len=1,.oobbuf=spare,
				.ooblen=n,.ooboffs=off,.mode=MTD_OPS_AUTO_OOB};
			memset(spare,0xce,sizeof(spare));
			reads=0; assert(!mtd_read_oob(&c.mtd,start,&o));
			assert(reads>=2 && o.retlen==1 && payload[0]==6 && o.oobretlen==n);
			if (!off) {
				struct mtd_read_req r={.start=start,.len=1,.usr_data=(uintptr_t)payload,
					.ooblen=n,.usr_oob=(uintptr_t)spare,.mode=MTD_OPS_AUTO_OOB};
				memset(spare,0xce,sizeof(spare)); reads=0;
				assert(!mtdchar_read_ioctl(&c.mtd,&r));
				assert(r.start==start+1 && r.len==1 && r.ooblen==n);
			}
			for (unsigned j=0;j<n;j++) {
				unsigned k=off+j;
				assert(spare[j]==(k<2*a.oobavail ? 16*(6+k/a.oobavail)+k%a.oobavail
								 : 128+k-2*a.oobavail));
			}
			assert(spare[n]==0xce);
		}
		/* Data can outlive OOB across a member boundary as well. */
		u8 stream[1027];
		for (unsigned off=0;off<a.oobavail;off++) {
			struct mtd_oob_ops o={.len=sizeof(stream),.datbuf=stream,
				.ooblen=1,.oobbuf=spare,.ooboffs=off,.mode=MTD_OPS_AUTO_OOB};
			reads=0; assert(!mtd_read_oob(&c.mtd,3072,&o));
			assert(o.retlen==sizeof(stream) && o.oobretlen==1 && spare[0]==96+off);
			for (unsigned j=0;j<sizeof(stream);j++)
				assert(stream[j]==(j<1024 ? 6+j/512 : 128));
		}
	}
	/* Return values and numeric counters are separate provider interfaces. */
	int statuses[]={0,-EUCLEAN,-EBADMSG,-EIO};
	for (unsigned i=0;i<3;i++) for (unsigned j=0;j<4;j++) for (unsigned stats=0;stats<2;stats++) {
		first_status=statuses[i]; second_status=statuses[j]; count_ecc=stats;
		int want=j==3 ? -EIO : (i==2 || j==2) ? -EBADMSG : (i||j) ? -EUCLEAN : 0;
		struct mtd_read_req r={.start=4096-512,.len=1,.usr_data=(uintptr_t)payload,
			.ooblen=a.oobavail+b.oobavail,.usr_oob=(uintptr_t)spare,.mode=MTD_OPS_AUTO_OOB};
		reads=0; assert(mtdchar_read_ioctl(&c.mtd,&r)==want && reads==2);
		assert(r.start==4096-511 && r.len==1);
		assert(r.ecc_stats.uncorrectable_errors==stats*((i==2)+(j==2)));
		assert(r.ecc_stats.corrected_bitflips==3*stats*((i==1)+(j==1)));
		assert(r.ecc_stats.max_bitflips==2*stats*(i==1||j==1));
	}
	first_status=-EBADMSG; second_status=0; count_ecc=false;
	struct mtd_read_req r={.start=4096-512,.len=1,.usr_data=(uintptr_t)payload,
		.ooblen=a.oobavail+b.oobavail,.usr_oob=(uintptr_t)spare,.mode=MTD_OPS_AUTO_OOB};
	reads=0; copy_calls=0; fail_copy=5;
	assert(mtdchar_read_ioctl(&c.mtd,&r)==-EFAULT && reads==2);
	fail_copy=0; first_status=0;
	r=(struct mtd_read_req){.start=4096-512,.len=1,.usr_data=(uintptr_t)payload,
		.ooblen=a.oobavail+b.oobavail,.usr_oob=(uintptr_t)spare,.mode=MTD_OPS_AUTO_OOB};
	counts_without_status=true; reads=0;
	assert(mtdchar_read_ioctl(&c.mtd,&r)==-EBADMSG && reads==2);
	assert(r.ecc_stats.uncorrectable_errors==1 && r.ecc_stats.corrected_bitflips==3 &&
	       r.ecc_stats.max_bitflips==2);
	counts_without_status=false;
}
#endif
#if CHECK_WRITE_VALID
static int one_member(struct mtd_info *m, loff_t a, struct mtd_oob_ops *o)
{
	return o->datbuf ? onenand_read_ops_nolock(m,a,o) : onenand_read_oob_nolock(m,a,o);
}
static void check_member_pairing(struct mtd_info dev, struct onenand_chip *chip)
{
	dev.size=4096; dev.priv=chip; dev._read_oob=one_member;
	struct mtd_concat c={.mtd=dev,.num_subdev=2,.subdev={&dev,&dev}};
	c.mtd.size=8192; c.mtd.master.oob_device=concat_oob_device; c.mtd._read_oob=concat_read_oob;
	u8 data[512],spare[64];
	for (unsigned mode=0;mode<=MTD_OPS_AUTO_OOB;mode++)
	for (unsigned at=3072;at<=3584;at+=256)
	for (unsigned d=0;d<=2;d++)
	for (unsigned off=0,w=mode==MTD_OPS_AUTO_OOB?8:16;off<w;off++) {
		unsigned n=3*w-off;
		struct mtd_oob_ops o={.len=d,.datbuf=d?data:NULL,.ooblen=n,.oobbuf=spare,
			.ooboffs=off,.mode=mode};
		memset(spare,0xcc,sizeof(spare));
		assert(!mtd_read_oob(&c.mtd,at,&o) && o.retlen==d && o.oobretlen==n);
		for (unsigned j=0;j<d;j++) assert(data[j]==at/512);
		for (unsigned j=0;j<n;j++)
			assert(spare[j]==spare_at((at/512+(off+j)/w)%8,lane(mode,(off+j)%w)));
		assert(spare[n]==0xcc);
	}
}
static void check_write_units(struct mtd_info dev)
{
	u8 data[4609]={},spare[145]={};
	struct mtd_info plain=dev;
	plain.size=dev.size=4096*2; plain.master.oob_write_valid=NULL;
	plain._write_oob=raw_program;
	struct mtd_concat c={.mtd=dev,.num_subdev=2,.subdev={&plain,&dev}};
	c.mtd.size=2*dev.size; c.mtd.master.oob_device=concat_oob_device; c.mtd._write_oob=concat_write_oob;
	for (unsigned mode=0;mode<=MTD_OPS_RAW;mode++) {
		unsigned w=mode==MTD_OPS_AUTO_OOB?8:16, at=programs, raw=raw_programs;
		assert(!write_req(&dev,0,NULL,0,spare,w,mode) && doc.oob_write_ofs==0);
		assert(write_req(&dev,0,data,4608,spare,8*w+1,mode)==-EINVAL);
		assert(write_req(&dev,0,data,4609,spare,w,mode)==-EINVAL);
		assert(write_req(&dev,0,data,4609,NULL,0,mode)==-EINVAL);
		assert(write_req(&dev,1,data,4608,spare,w,mode)==-EINVAL);
		assert(write_req(&c.mtd,plain.size-512,data,1024,spare,w+1,mode)==-EINVAL);
		assert(write_req(&c.mtd,plain.size-512,data,513,spare,w,mode)==-EINVAL);
		assert(programs==at && raw_programs==raw && doc.oob_write_ofs==0);
		assert(!write_req(&dev,0,data,1024,spare,w,mode) && programs==at+2);
		assert(doc.oob_write_ofs==-1 && !memcmp(last_program,(u8[16]){},16));
		assert(!write_req(&dev,0,data,4608,spare,9*w,mode) && programs==at+11);
	}
	/* A previously staged page still gets its own bytes and ECC mode
	 * when it falls in the data-only part of a subsequent combined write. */
	memset(spare,0x6b,16);
	assert(!write_req(&dev,512,NULL,0,spare,16,MTD_OPS_RAW));
	memset(spare+16,0xa2,8);
	assert(!write_req(&dev,0,data,1024,spare+16,8,MTD_OPS_AUTO_OOB));
	assert(doc.oob_write_ofs==-1 && !programmed_mode && !memcmp(last_program,spare,16));
}
#endif
#if CHECK_SPLIT_BCH
static void check_bch(struct mtd_info m)
{
	typeof(*doc.cascade) cascade={};
	u8 data[1024],spare[32];
	const unsigned base=DOC_LAYOUT_PAGES_PER_BLOCK*DOC_LAYOUT_BLOCK_FIRST_DATA;
	m.size=(base+8)*512; doc.cascade=&cascade;
	for (unsigned mode=0;mode<=MTD_OPS_RAW;mode++)
	for (unsigned byte=0;byte<DOC_ECC_BCH_TOTAL_BYTES;byte++)
	for (unsigned bit=0;bit<8;bit++) {
		unsigned n=mode==MTD_OPS_AUTO_OOB ? 8 : 16;
		struct mtd_req_stats stats={};
		struct mtd_oob_ops o={.mode=mode,.len=sizeof(data),.datbuf=data,
			.ooblen=2*n,.oobbuf=spare,.stats=&stats};
		ecc_row=base; ecc_count=1; ecc_positions[0]=byte*8+bit;
		int ret=doc_read_oob(&m,base*512,&o);
		assert(ret==(mode!=MTD_OPS_RAW) && stats.corrected_bitflips==(mode!=MTD_OPS_RAW));
		assert(stats.max_bitflips==(mode!=MTD_OPS_RAW));
		assert(o.retlen==sizeof(data) && o.oobretlen==2*n);
		for (unsigned j=0;j<sizeof(data);j++)
			assert(data[j]==(u8)((base+j/512) ^ (mode!=MTD_OPS_RAW && j==byte && byte<512 ? 128>>bit : 0)));
		for (unsigned j=0;j<2*n;j++) {
			unsigned phys=lane(mode,j%n);
			assert(spare[j]==(spare_at(base+j/n,phys) ^
				(mode!=MTD_OPS_RAW && j<n && phys<8 && byte==512+phys ? 128>>bit : 0)));
		}
	}
	struct mtd_req_stats stats={};
	struct mtd_oob_ops o={.mode=MTD_OPS_PLACE_OOB,.len=sizeof(data),.datbuf=data,.stats=&stats};
	uncorrectable_row=base+1; ecc_count=2; ecc_positions[0]=0; ecc_positions[1]=4159;
	assert(doc_read_oob(&m,base*512,&o)==-EBADMSG && o.retlen==sizeof(data));
	assert(stats.uncorrectable_errors==1 && stats.corrected_bitflips==2 && stats.max_bitflips==2);
	ecc_row=uncorrectable_row=-1; doc.cascade=NULL;
}
#endif
#if CHECK_SUBPAGE_ALIGNMENT
static void check_subpage_alignment(void)
{
	enum { PAGE = 2048, BLOCK = 64 * PAGE, SPARE = 64 };
	static u8 data[BLOCK + PAGE], spare[2 * SPARE], pagebuf[PAGE], oobbuf[SPARE];
	struct mtd_info raw = { .writesize=PAGE, .erasesize=BLOCK, .size=2*BLOCK,
		.oobsize=SPARE, .oobavail=32, .flags=MTD_WRITEABLE, .ooblayout=&layout,
		.master.oob_write_per_page=true, ._write_oob=nand_write_oob }, one=raw;
	struct nand_chip chip = { .mtd=&raw, .data_buf=pagebuf, .oob_poi=oobbuf,
		.chip_shift=18, .page_shift=11, .pagemask=127, .pagecache.page=127,
		.ecc={ .write_oob=raw_write_spare, .write_oob_raw=raw_write_spare } };
	struct onenand_chip ochip = { .command=cmd, .wait=ready, .read_bufferram=buffer,
		.write_bufferram=put_buffer, .writesize=PAGE, .page_buf=pagebuf, .oob_buf=oobbuf };
	raw.priv=&chip;
	one.priv=&ochip;
	one._write_oob=onenand_write_oob;
	for (unsigned shift=0; shift<=2; shift+=2) {
		unsigned unit=PAGE >> shift;
		raw.subpage_sft=one.subpage_sft=shift;
		chip.subpagesize=ochip.subpagesize=unit;
		for (unsigned i=0; i<2; i++) {
			struct mtd_info *dev=i ? &one : &raw;
			unsigned *programs=i ? &one_programs : &raw_page_programs;
			for (unsigned o=0; o<=SPARE; o+=SPARE) {
				u8 *buf=o ? spare : NULL;
				struct mtd_oob_ops whole={.mode=MTD_OPS_PLACE_OOB,
					.len=BLOCK+1, .datbuf=data, .ooblen=o, .oobbuf=buf};
				unsigned n=*programs;
				assert(mtd_write_oob(dev,0,&whole)==-EINVAL && *programs==n);
				/* Same provider and ioctl, with the previous admission policy. */
				dev->master.oob_write_valid=NULL;
				assert(write_req(dev,0,data,BLOCK+1,buf,o,MTD_OPS_PLACE_OOB)==-EINVAL);
				assert(*programs==n+64);
				n=*programs;
				dev->master.oob_write_valid=mtd_oob_write_subpage_aligned;
				unsigned allocations=alloc_calls;
				assert(write_req(dev,0,data,BLOCK+1,buf,o,MTD_OPS_PLACE_OOB)==-EINVAL);
				assert(write_req(dev,1,data,unit,buf,o,MTD_OPS_PLACE_OOB)==-EINVAL);
				assert(*programs==n && alloc_calls==allocations);
				assert(!write_req(dev,0,data,BLOCK+unit,buf,o,MTD_OPS_PLACE_OOB));
				assert(*programs==n+65);
				assert(!write_req(dev,unit,data,unit,buf,o,MTD_OPS_PLACE_OOB));
				assert(*programs==n+66);
			}
			unsigned n=*programs;
			assert(!write_req(dev,1,NULL,0,spare,SPARE+1,MTD_OPS_PLACE_OOB));
			assert(*programs==n+2);
		}
		/* Exhaust OOB on the first member; the second still checks main data. */
		for (unsigned i=0; i<2; i++) {
			struct mtd_info *a=i ? &one : &raw, *b=i ? &raw : &one;
			struct mtd_concat c={.mtd=*a, .num_subdev=2, .subdev={a,b}};
			c.mtd.size=a->size+b->size;
			c.mtd.master.oob_device=concat_oob_device;
			c.mtd.master.oob_write_valid=NULL;
			c.mtd._write_oob=concat_write_oob;
			for (unsigned o=0; o<=SPARE; o+=SPARE) {
				unsigned rn=raw_page_programs, on=one_programs;
				u8 *buf=o ? spare : NULL;
				assert(write_req(&c.mtd,a->size-PAGE,data,PAGE+1,buf,o,
						 MTD_OPS_PLACE_OOB)==-EINVAL);
				assert(raw_page_programs==rn && one_programs==on);
				assert(!write_req(&c.mtd,a->size-PAGE,data,PAGE+unit,buf,o,
						  MTD_OPS_PLACE_OOB));
				assert(raw_page_programs==rn+1 && one_programs==on+1);
			}
		}
	}
	struct mtd_info byte_writable=raw;
	byte_writable.master.oob_write_valid=NULL;
	byte_writable._write_oob=raw_program;
	unsigned prior=raw_programs;
	assert(!write_req(&byte_writable,1,data,BLOCK+1,NULL,0,MTD_OPS_PLACE_OOB));
	assert(raw_programs==prior+2);
	puts("raw NAND and OneNAND: misaligned tail 64 -> 0 page programs; aligned tail 65; "
	     "spare-only and concat controls passed");
}
#endif
int main(void)
{
	struct mtd_info m = { .size=512*128, .writesize=512, .erasesize=512*8,
		.oobsize=16, .oobavail=8, .flags=MTD_WRITEABLE, .priv=&doc,
		.master.oob_write_mode=MTD_OOB_WRITE_STAGED, .ooblayout=&layout,
#if CHECK_WRITE_VALID
		.master.oob_write_valid=doc_oob_write_valid,
#endif
		._read_oob=doc_read_oob, ._write_oob=doc_write_oob };
	struct mtd_info a=m, b=m;
#if CHECK_SUBPAGE_ALIGNMENT
	check_subpage_alignment();
#endif
#if CHECK_MEMBER_SPANS
	check_members();
#endif
#if CHECK_SPLIT_BCH
	check_bch(m);
#endif
	a.parent=&m; b.parent=&a;
	const unsigned origins[][2]={{0,0},{0,1},{511,2},{257,255}};
	u8 data[1024], oob[96], old[16], scratch[16], source[48];
	for (unsigned i=0; i<sizeof(source); ++i) source[i]=1+i;
	for (unsigned k=0; k<4; ++k) {
		a.part.offset=origins[k][0]; a.size=m.size-a.part.offset;
		b.part.offset=origins[k][1]; b.size=a.size-b.part.offset;
		for (unsigned mode=0; mode<=MTD_OPS_RAW; ++mode)
		for (unsigned at=510; at<=513; ++at)
		for (unsigned n=0; n<=48; ++n) {
			unsigned base=at+a.part.offset+b.part.offset;
			memset(oob,0xce,sizeof(oob)); memset(data,0xee,sizeof(data));
			struct mtd_read_req r = { .mode=mode, .start=at, .len=1,
				.usr_data=(uintptr_t)data, .ooblen=n, .usr_oob=(uintptr_t)(oob+1) };
			assert(!mtdchar_read_ioctl(&b,&r) && !live_allocs && !lock_depth);
			assert(r.start==at+1 && r.len==1 && r.ooblen==n && data[0]==base/512);
			verify_spare(oob+1,n,mode,base/512,0);
			assert(oob[0]==0xce && oob[n+1]==0xce);
			++checks;
		}
	}
	u8 page_buf[512], bbt[4]={};
	struct bbm_info bbm={.bbt=bbt};
	struct onenand_chip chip = { .command=cmd, .wait=ready, .read_bufferram=buffer,
		.write_bufferram=put_buffer, .subpagesize=256, .writesize=512,
		.oob_buf=scratch, .page_buf=page_buf, .bbm=&bbm, .badblockpos=5 };
#if CHECK_WRITE_VALID
	check_member_pairing(m,&chip);
	check_write_units(m);
#endif
	for (unsigned provider=0; provider<4; ++provider)
	for (unsigned mode=0; mode<=(provider ? MTD_OPS_AUTO_OOB : MTD_OPS_RAW); ++mode)
	for (unsigned at=510; at<514; ++at)
	for (unsigned off=0; off<(mode==MTD_OPS_AUTO_OOB?8u:16u); ++off)
	for (unsigned n=1; n<=(provider<2 ? 40u : 1u); ++n) {
		m.priv=provider ? (void *)&chip : (void *)&doc;
		memset(oob,0xce,sizeof(oob));
		struct mtd_oob_ops ops={ .mode=mode, .oobbuf=oob+1, .ooblen=n, .ooboffs=off,
			.datbuf=provider>1 ? data : NULL, .len=provider>1 };
		int rc = !provider ? doc_read_oob(&m,at,&ops) :
			 provider==1 ? onenand_read_oob_nolock(&m,at,&ops) :
			 provider==2 ? onenand_read_ops_nolock(&m,at,&ops) :
				       onenand_mlc_read_ops_nolock(&m,at,&ops);
		assert(!rc && ops.oobretlen==n && oob[0]==0xce && oob[n+1]==0xce);
		verify_spare(oob+1,n,mode,at/512,off);
		++checks;
	}
	m.priv=&chip;
	unsigned one_checks=0;
	for (unsigned combined=0; combined<2; ++combined)
	for (unsigned mode=MTD_OPS_PLACE_OOB; mode<=MTD_OPS_AUTO_OOB; ++mode) {
		unsigned avail=mode==MTD_OPS_AUTO_OOB ? 8 : 16;
		for (unsigned off=0; off<avail; ++off)
		for (unsigned n=1; n<=avail-off; ++n) {
			unsigned at=combined ? 768 : 621, count=one_programs;
			struct mtd_oob_ops op={.ooboffs=off,.mode=mode,.oobbuf=source,.ooblen=n,
				.datbuf=combined ? data : NULL,.len=combined ? 256 : 0};
			u8 expected[16]; memset(expected,0xff,sizeof(expected));
			for (unsigned j=0; j<n; ++j) expected[lane(mode,off+j)]=source[j];
			int ret=combined ? onenand_write_ops_nolock(&m,at,&op) :
					   onenand_write_oob_nolock(&m,at,&op);
			assert(!ret && op.oobretlen==n && op.retlen==op.len && one_programs==count+1);
			assert(one_page==1 && !memcmp(expected,one_programmed,16));
			++one_checks;
		}
	}
	assert(!onenand_default_block_markbad(&m,4096) && bbt[0]==4 && one_page==8);
	for (unsigned j=0; j<16; ++j)
		assert(one_programmed[j]==(j/2==2 ? 0 : 0xff));
	m.priv=&doc;
	doc.oob_write_ofs=-1;
	assert(!write_req(&m,0,data,512,source,16,MTD_OPS_RAW));
	assert(!memcmp(last_program,source,16));
	assert(!write_req(&m,512,NULL,0,source,16,MTD_OPS_RAW));
	memcpy(old,doc.oob_write_buf,16);
	unsigned cnt=programs, allocations=alloc_calls;
	assert(write_req(&m,0,data,512,source,16,MTD_OPS_AUTO_OOB)==-EINVAL);
	assert(programs==cnt && alloc_calls==allocations && doc.oob_write_ofs==512);
	assert(!memcmp(old,doc.oob_write_buf,16));
	fail_program=true;
	assert(write_req(&m,512,data,512,NULL,0,MTD_OPS_AUTO_OOB)==-EIO);
	assert(doc.oob_write_ofs==512 && programs==cnt);
	fail_program=false;
	assert(!write_req(&m,512,data,512,NULL,0,MTD_OPS_AUTO_OOB));
	assert(!memcmp(last_program,old,16) && !programmed_mode && doc.oob_write_ofs==-1);
	assert(!write_req(&m,512,data,512,NULL,0,MTD_OPS_AUTO_OOB));
	assert(!memcmp(last_program,(u8[16]){},16) && programmed_mode);
	assert(!write_req(&m,512,NULL,0,source,16,MTD_OPS_RAW));
	assert(!write_req(&m,512,data,512,source+16,16,MTD_OPS_RAW));
	assert(!memcmp(last_program,source+16,16) && doc.oob_write_ofs==-1);

	/* Per-member lookup, including a partition of a nested concatenation. */
	struct mtd_info raw=m;
	raw.master.oob_write_mode=MTD_OOB_WRITE_PER_PAGE;
	raw.master.oob_write_per_page=true; raw.master.oob_write_valid=NULL;
	raw._write_oob=raw_program;
	struct mtd_concat c={ .mtd=m, .num_subdev=2, .subdev={&raw,&m} };
	c.mtd.size=2*m.size;
#if CHECK_MEMBER_SPANS
	c.mtd.master.oob_device=concat_oob_device;
#else
	c.mtd.master.oob_write_region=concat_oob_write_region;
#endif
	c.mtd._write_oob=concat_write_oob;
	struct mtd_concat outer={ .mtd=m, .num_subdev=2, .subdev={&raw,&c.mtd} };
	outer.mtd.size=3*m.size; outer.mtd.master=c.mtd.master;
	outer.mtd._write_oob=concat_write_oob;
	b.parent=&outer.mtd; b.part.offset=m.size; b.size=c.mtd.size;
	struct mtd_write_req wr={ .len=512, .ooblen=32, .mode=MTD_OPS_RAW };
	wr.start=m.size-1024; assert(valid_write(&b,&wr));
	wr.start=m.size-512; assert(!valid_write(&b,&wr));
#if CHECK_MEMBER_SPANS
	struct mtd_oob_span span=mtd_oob_span(&b,wr.start);
	assert(span.mtd==&raw && span.len==512 && span.start==m.size-512);
#else
	u64 span=1024; assert(mtd_oob_write_region(&b,wr.start,&span)==MTD_OOB_WRITE_PER_PAGE && span==512);
#endif
	wr.start=m.size; wr.len=0; wr.ooblen=16; assert(valid_write(&b,&wr));
	cnt=programs;
	unsigned raw_before=raw_programs;
	assert(!write_req(&b,m.size-1024,data,512,source,32,MTD_OPS_RAW));
	assert(raw_programs==raw_before+2 && programs==cnt);
	assert(write_req(&b,m.size-512,data,512,source,32,MTD_OPS_RAW)==-EINVAL);
	assert(write_req(&b,m.size-512,NULL,0,source,32,MTD_OPS_RAW)==-EINVAL);
	assert(raw_programs==raw_before+2 && programs==cnt && doc.oob_write_ofs==-1);
	assert(!write_req(&b,m.size,NULL,0,source,16,MTD_OPS_RAW));
	assert(doc.oob_write_ofs==0 && !write_req(&b,m.size,data,512,NULL,0,MTD_OPS_RAW));
	assert(programs==cnt+1 && !memcmp(last_program,source,16) && doc.oob_write_ofs==-1);
	/* SLC walks logical write units. Ordinary partitions use the master's column. */
	const unsigned widths[]={3,16,512};
	for (unsigned i=0; i<3; ++i) for (unsigned slc=0; slc<2; ++slc) {
		unsigned w=widths[i]; a=m; b=m; a.parent=&m; b.parent=&a;
		a.part.offset=w-1; b.part.offset=3; b.writesize=w; b.size=5*w-1;
		b.flags=slc ? MTD_SLC_ON_MLC_EMULATION : 0;
		u64 origin=slc ? 0 : a.part.offset+b.part.offset;
		for (unsigned at=0; at<=b.size; ++at) for (unsigned off=0; off<=8; ++off) {
			u64 pages=(origin+b.size)/w-(origin+at)/w;
			u64 cap=pages && off<8 ? 8*pages-off : 0;
			struct mtd_oob_ops op={.mode=MTD_OPS_AUTO_OOB,.ooboffs=off,.ooblen=cap};
			assert(valid_range(&b,at,&op));
			++op.ooblen; assert(!valid_range(&b,at,&op));
		}
	}
	/* A successful provider call with no progress must not spin. */
	m._read_oob=zero_read; m._write_oob=zero_write;
	m.master.oob_write_valid=NULL;
	struct mtd_read_req rd={ .len=1, .usr_data=(uintptr_t)data };
	assert(mtdchar_read_ioctl(&m,&rd)==-EIO && !rd.len && !rd.start);
	assert(write_req(&m,0,data,1,NULL,0,MTD_OPS_RAW)==-EIO);
	m.master.oob_write_mode=MTD_OOB_WRITE_NATIVE;
	m._read_oob=short_io; m._write_oob=short_io;
	for (short_kind=0; short_kind<4; ++short_kind) {
		rd=(struct mtd_read_req){ .len=1024,.ooblen=32,.mode=MTD_OPS_RAW,
			.usr_data=(uintptr_t)data,.usr_oob=(uintptr_t)oob };
		memset(oob,0xce,sizeof(oob)); short_calls=0;
		int want=short_kind==2 ? 0 : short_kind==1 ? -EBADMSG : -EIO;
		assert(mtdchar_read_ioctl(&m,&rd)==want);
		assert(short_calls==(short_kind==2 ? 2u : 1u));
		assert(rd.start==rd.len && rd.len==(short_kind==2 ? 1024u : 0u));
		assert(rd.ooblen==(short_kind==2 ? 32u : short_kind==3 ? 0u : 1u));
		assert(oob[rd.ooblen]==0xce);
		short_calls=0;
		assert(write_req(&m,0,data,1024,source,32,MTD_OPS_RAW)==want);
		assert(short_calls==(short_kind==2 ? 2u : 1u));
	}
	assert(!lock_depth && !live_allocs);
	printf("%u byte-exact reads, %u OneNAND writes and bad-block marker; "
	       "durable write, retry, concat and no-progress checks passed\n", checks, one_checks);
}
