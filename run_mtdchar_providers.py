#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Bounded provider models: physical spare positions and staged versus durable writes."""
from itertools import product
import sys
from mtdchar_cases import TLC
import run as tlc

READ, WRITE = "MtdOobProviderRead", "MtdOobStagedWrite"
modules = {READ: dict(invariants=["ByteIdentity", "NoOvercount", "ReturnedStart"],
                      actions=["ReadPage"]),
           WRITE: dict(invariants=["NoPartialProgram", "SlotOwnership", "ReportedStatus"],
                       actions=["Enter", "IO", "Finish"])}


def read(outer=0, inner=0, at=0, off=0, count=17, auto=False, one=True, data=0):
    return dict(outer=outer, inner=inner, at=at, off=off, count=count,
                auto=auto, one=one, data=data)


def op(at, d, o, tag):
    return dict(at=at, d=d, o=o, tag=tag)


def cases():
    result = []

    def add(module, name, rows, mutation="none", failure=None):
        key = "Requests" if module == READ else "Scripts"
        result.append(dict(module=module, name="provider-"+name, expected=failure,
                           kind="mutation" if failure else "positive",
                           constants={key: tuple(rows), "Mutation": mutation}))

    rows = (read(a,b,c,off,n,auto,one,d)
            for a,b,c in ((0,0,0),(0,1,7),(3,6,2),(4,4,7))
            for auto,one in product((False,True), repeat=2)
            for off in (0,2,7) for n in (1,8,9,16,17,25) for d in (0,1))
    add(READ, "page-and-layout", rows)
    add(READ, "partition-origin", [read(inner=1,at=7,data=1)],
        "relative-page", "ByteIdentity")
    add(READ, "final-onenand-count", [read()], "original-length", "NoOvercount")
    add(READ, "docg3-ecc-lanes", [read(one=False,auto=True,count=8)],
        "physical-auto", "ByteIdentity")
    add(READ, "onenand-column", [read(inner=1,count=4)], "data-as-oob", "ByteIdentity")
    small = [op(at,d,o,10) for at in (0,1) for d,o in product(range(3),repeat=2) if d or o]
    rows = [dict(staged=set(staged), ops=(first, dict(second,tag=20)))
            for staged in ((),(0,1,2,3),(1,),(2,3))
            for first,second in product(small,repeat=2)]
    add(WRITE, "program-vs-stage", rows)
    def staged(*ops): return dict(staged={0,1,2,3}, ops=ops)
    add(WRITE, "implicit-stage", [staged(op(0,1,2,10))],
        "admit-staged-tail", "NoPartialProgram")
    add(WRITE, "explicit-overridden", [staged(op(0,0,1,10),op(0,1,1,20))],
        "prefer-stale", "NoPartialProgram")
    add(WRITE, "slot-reuse", [staged(op(0,0,1,10),op(0,1,0,20))],
        "keep-slot", "SlotOwnership")
    return result


if __name__ == "__main__":
    raise SystemExit(tlc.main(sys.argv[1:], cases=cases(), toolchain=TLC, modules=modules))
