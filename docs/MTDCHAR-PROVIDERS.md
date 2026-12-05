# MTD spare-area transfers

The chunk model checks the two byte streams used by MEMREAD and MEMWRITE.
The provider models add two questions a byte-count test alone cannot answer:
which physical spare bytes were returned, and which pages actually reached
the medium?

| Check | Oracle | Error caught by a control |
| --- | --- | --- |
| Partition and OneNAND reads | Page and physical byte on each request, with separate data and OOB offsets | Using the partition offset or data column as the OOB origin; reading a whole final page instead of the requested remainder |
| OneNAND spare RAM | Word-aligned accesses inside one physical bank; a data-only page has no client spare bytes | Reading a word at the last odd column, consulting an empty OOB request, or continuing after its bytes run out |
| DiskOnChip G3 AUTO reads | Physical bytes 0–6 and 15, in order | Returning ECC bytes instead of the last free byte |
| Staged and programmed writes | Medium contents and pending slot after each call | Programming the first page of a rejected mixed write, overriding explicit OOB, or reusing an already-consumed slot |
| Short transfers | Both remaining streams must be representable at the next address | Retrying without progress or skipping part of a spare area |
| Concat members | Sequence of physical page and spare-column pairs, with a different capacity on either side | Programming a prefix of an invalid write or ending a read when only its data buffer is full |
| Data-driven concat member | Complete requested spare sequence even when a member stops on its last main-data page | Returning success after just one of several requested spare areas |
| Whole-page writes | Independent byte-by-byte admission on each member before any program or staging operation | A partial final spare area discovered after programming a prefix; rejecting a valid data-only tail |
| NAND data alignment | Every requested main-data byte belongs to a fully requested writable subpage; an OOB-only request needs none | Programming a prefix before rejecting a partial last subpage, requiring full pages, or restricting OOB-only writes |
| ECC across calls | Most severe ECC status seen, independent of optional numeric counts | Losing an earlier error on a later clean read |
| DiskOnChip G3 BCH output | Destination and bit number in the returned data or selected OOB layout | Copying spare bytes before correcting them |
| DiskOnChip G3 multi-page ECC | Maximum corrected bits on one page, with errors taking precedence | Losing an earlier correction when the last page is clean |

Run `python3 run_mtdchar_model.py --download` and
`python3 run_mtdchar_providers.py --download` for bounded TLC exploration.
The write model explores pairs of requests on four pages with homogeneous
and mixed write policies. The read model varies nested partition offsets,
the initial data and spare columns, layout and final-page length. Controls
must violate their named invariant; a tool failure is not a counterexample.

Run `python3 check_onenand_spare.py --kernel /path/to/linux` on the standalone
OneNAND fixes. The fixture runs the normal and synchronous BufferRAM readers
on tagged RAM, checks every nonempty range in the 32-, 64-, 128-byte and
Flex layouts, and verifies that data-only writes still program erased spare
bytes. It also checks the internal full-spare destination used by Flex and
a two-page data request whose spare bytes run out on page one. The commands,
bank selection and ready status are simulated; this is not a hardware test.

The source checks compose the OneNAND read functions with real concat dispatch.
They also submit a partial final spare area across a buffer or device boundary
and count calls to the DiskOnChip page-program stub. These are RAM fixtures,
not measurements of either chip.

For raw NAND and OneNAND, the fixture runs the actual ioctl and driver write
loops with a page-program recorder. With 2 KiB pages and a 128 KiB eraseblock,
an extra data byte must be rejected before the first program. Turning off
the admission callback gives 64 programs before the error; an aligned
512-byte tail succeeds with 65. The checks include data with and without OOB,
full-page-only devices, OOB-only writes at unaligned data addresses, and a
request ending on the second member of a concat in either driver order.

With a matching kernel checkout, run:

```sh
python3 check_mtdchar_providers.py --kernel /path/to/linux --require-subpage-alignment
python3 run_mtdchar.py --candidate-source /path/to/linux/drivers/mtd/mtdchar.c
```

Omit `--require-subpage-alignment` only when checking an earlier draft.
The first command runs the candidate's real ioctl, OOB layout, partition
translation, concatenation and driver functions with tagged RAM pages. It
also checks failed programming and retry, both OneNAND read implementations,
spare-only and combined OneNAND writes, bad-block marker placement, unaligned
partition ends, and progress returned to userspace. With the member-aware
implementation it also checks both orders of unequal member capacities,
first-page OOB offsets, error precedence with and without numeric counters,
and rejection before the first program. With split BCH buffers it checks
every decoded bit position in the 527-byte data/spare/parity codeword in
PLACE, AUTO and RAW modes, followed by a clean page. The BCH decoder supplies
synthetic positions; its mathematics and the controller are not tested. The second
checks traces from the generic chunker against the TLA+ planner. The results
record which function bodies ran. Neither run accesses flash or establishes
OneNAND command timing, ECC-engine behavior, power-fail guarantees or
correctness for an untested driver.
