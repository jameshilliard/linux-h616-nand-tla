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
                       actions=["Enter", "IO", "Finish"]),
           "MtdOobConcat": dict(invariants=["Admission","Complete"], actions=["Admit","Transfer"]),
           "MtdOobWriteAdmission": dict(invariants=["NoPartialProgram","Result"], actions=["Admit","Page"]),
           "MtdDocg3Bch": dict(invariants=["CorrectOutput"], actions=["Route"]),
           "MtdDocg3ReadEcc": dict(invariants=["Result"], actions=["Page"]),
           "MtdOneNandSpareAccess": dict(invariants=["WordWindow", "EmptySpare", "Complete"],
                                        actions=["Page"])}


def read(outer=0, inner=0, at=0, off=0, count=17, auto=False, one=True, data=0):
    return dict(outer=outer, inner=inner, at=at, off=off, count=count,
                auto=auto, one=one, data=data)


def op(at, d, o, tag):
    return dict(at=at, d=d, o=o, tag=tag)


def cases():
    result = []

    def add(module, name, rows, mutation="none", failure=None):
        key = "Scripts" if module == WRITE else "Requests"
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
    def spare(write, auto, ptr, off, count):
        return dict(write=write, auto=auto, ptr=ptr, off=off, count=count)
    rows = [spare(w,a,p,o,0) for w,a,p in product((False,True), repeat=3) for o in (0,1,19)]
    for w,a in product((False,True), repeat=2):
        capacity = 4 if a else 8
        rows.extend(spare(w,a,True,o,n) for o in range(capacity)
                    for n in range(1,2*capacity-o+1))
    add("MtdOneNandSpareAccess","onenand-spare-bus",rows)
    add("MtdOneNandSpareAccess","onenand-spare-odd",[spare(False,False,True,7,1)],
        "direct-partial","WordWindow")
    add("MtdOneNandSpareAccess","onenand-spare-empty",[spare(True,False,True,19,0)],
        "pointer-only","EmptySpare")
    add("MtdOneNandSpareAccess","onenand-spare-exhausted",[spare(False,True,True,3,1)],
        "pointer-only","EmptySpare")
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
    def concat(a,b,p,o,n,d):
        return dict(first=a,second=b,page=p,off=o,oob=n,data=d)
    add("MtdOobConcat","member-walk",
        [concat(a,b,p,o,n,d) for a,b,p,o,n,d in product((1,3),(1,3),range(4),
                                                         range(3),range(14),range(3))])
    add("MtdOobConcat","first-capacity",[concat(3,1,1,0,6,0)],
        "first-only","Admission")
    add("MtdOobConcat","data-done-before-spare",[concat(3,1,1,0,4,1)],
        "stop-at-data","Complete")
    add("MtdOobConcat","data-driven-member",[concat(3,1,0,0,7,1)],
        "offer-whole-member","Complete")
    def admission(at,d,o,staged=(0,1),units=(1,1)):
        return dict(at=at,d=d,o=o,staged=set(staged),units=units)
    add("MtdOobWriteAdmission","whole-program-units",
        [admission(a,d,o,st) for a,d,o,st in product((0,1,4,7,8,12),(0,1,4,5,8,9,12),
                                                      (0,1,2,3,4,5,6), ((),(0,),(1,),(0,1)))])
    add("MtdOobWriteAdmission","late-spare-rejection",[admission(0,12,5)],
        "late-check","NoPartialProgram")
    add("MtdOobWriteAdmission","valid-data-only-tail",[admission(0,8,2)],
        "equal-counts","Result")
    add("MtdOobWriteAdmission","subpage-admission",
        [admission(a,d,o,(),u) for a,d,o,u in product(
            (0,1,2,4,6,7,8,10), (0,1,2,3,4,6,8,9,10,12), (0,1,4),
            ((1,1),(2,2),(4,4),(1,2),(2,1),(1,4),(4,1)))])
    add("MtdOobWriteAdmission","misaligned-data-tail",[admission(0,9,2,(),(1,2))],
        "unchecked-unit","NoPartialProgram")
    add("MtdOobWriteAdmission","valid-subpage",[admission(2,4,1,(),(2,2))],
        "force-full-page","Result")
    add("MtdOobWriteAdmission","spare-only-unaligned",[admission(1,0,2,(),(2,2))],
        "align-spare","Result")
    for mutation,failure in (("none",None),("copy-before-correction","CorrectOutput")):
        result.append(dict(module="MtdDocg3Bch",name="provider-bch-"+mutation,expected=failure,
                           kind="mutation" if failure else "positive",constants=dict(Mutation=mutation)))
    add("MtdDocg3ReadEcc","page-ecc-status",product(range(-2,5),repeat=3))
    add("MtdDocg3ReadEcc","clean-final-page",[(3,0)],"last-page","Result")
    return result


if __name__ == "__main__":
    raise SystemExit(tlc.main(sys.argv[1:], cases=cases(), toolchain=TLC, modules=modules))
