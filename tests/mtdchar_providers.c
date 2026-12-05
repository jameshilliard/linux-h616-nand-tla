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
int main(void)
{
	struct mtd_info m = { .size=512*128, .writesize=512, .erasesize=512*8,
		.oobsize=16, .oobavail=8, .flags=MTD_WRITEABLE, .priv=&doc,
		.master.oob_write_mode=MTD_OOB_WRITE_STAGED, .ooblayout=&layout,
		._read_oob=doc_read_oob, ._write_oob=doc_write_oob };
	struct mtd_info a=m, b=m;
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
	raw._write_oob=raw_program;
	struct mtd_concat c={ .mtd=m, .num_subdev=2, .subdev={&raw,&m} };
	c.mtd.size=2*m.size; c.mtd.master.oob_write_region=concat_oob_write_region;
	c.mtd._write_oob=concat_write_oob;
	struct mtd_concat outer={ .mtd=m, .num_subdev=2, .subdev={&raw,&c.mtd} };
	outer.mtd.size=3*m.size; outer.mtd.master.oob_write_region=concat_oob_write_region;
	outer.mtd._write_oob=concat_write_oob;
	b.parent=&outer.mtd; b.part.offset=m.size; b.size=c.mtd.size;
	struct mtd_write_req wr={ .len=512, .ooblen=32, .mode=MTD_OPS_RAW };
	wr.start=m.size-1024; assert(mtdchar_oob_tail_valid(&b,&wr));
	wr.start=m.size-512; assert(!mtdchar_oob_tail_valid(&b,&wr));
	u64 span=1024; assert(mtd_oob_write_region(&b,wr.start,&span)==MTD_OOB_WRITE_PER_PAGE && span==512);
	wr.start=m.size; wr.len=0; wr.ooblen=16; assert(mtdchar_oob_tail_valid(&b,&wr));
	cnt=programs;
	assert(!write_req(&b,m.size-1024,data,512,source,32,MTD_OPS_RAW));
	assert(raw_programs==2 && programs==cnt);
	assert(write_req(&b,m.size-512,data,512,source,32,MTD_OPS_RAW)==-EINVAL);
	assert(write_req(&b,m.size-512,NULL,0,source,32,MTD_OPS_RAW)==-EINVAL);
	assert(raw_programs==2 && programs==cnt && doc.oob_write_ofs==-1);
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
			assert(mtd_oob_range_valid(&b,at,&op));
			++op.ooblen; assert(!mtd_oob_range_valid(&b,at,&op));
		}
	}
	/* A successful provider call with no progress must not spin. */
	m._read_oob=zero_read; m._write_oob=zero_write;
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
