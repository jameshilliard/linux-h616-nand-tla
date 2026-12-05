# MTD spare-area transfers

The chunk model checks the two byte streams used by MEMREAD and MEMWRITE.
The provider models add two questions a byte-count test alone cannot answer:
which physical spare bytes were returned, and which pages actually reached
the medium?

| Check | Oracle | Error caught by a control |
| --- | --- | --- |
| Partition and OneNAND reads | Page and physical byte on each request, with separate data and OOB offsets | Using the partition offset or data column as the OOB origin; reading a whole final page instead of the requested remainder |
| DiskOnChip G3 AUTO reads | Physical bytes 0–6 and 15, in order | Returning ECC bytes instead of the last free byte |
| Staged and programmed writes | Medium contents and pending slot after each call | Programming the first page of a rejected mixed write, overriding explicit OOB, or reusing an already-consumed slot |
| Short transfers | Both remaining streams must be representable at the next address | Retrying without progress or skipping part of a spare area |

Run `python3 run_mtdchar_model.py --download` and
`python3 run_mtdchar_providers.py --download` for bounded TLC exploration.
The write model explores pairs of requests on four pages with homogeneous
and mixed write policies. The read model varies nested partition offsets,
the initial data and spare columns, layout and final-page length. Controls
must violate their named invariant; a tool failure is not a counterexample.

With a matching kernel checkout, run:

```sh
python3 check_mtdchar_providers.py --kernel /path/to/linux
python3 run_mtdchar.py --candidate-source /path/to/linux/drivers/mtd/mtdchar.c
```

The first command runs the candidate's real ioctl, OOB layout, partition
translation, concatenation and driver functions with tagged RAM pages. It
also checks failed programming and retry, both OneNAND read implementations,
spare-only and combined OneNAND writes, bad-block marker placement, unaligned
partition ends, and progress returned to userspace. The second
checks traces from the generic chunker against the TLA+ planner. The results
record which function bodies ran. Neither run accesses flash or establishes
OneNAND command timing, ECC-engine behavior, power-fail guarantees or
correctness for an untested driver.
