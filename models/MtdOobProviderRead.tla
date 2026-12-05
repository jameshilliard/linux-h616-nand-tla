---- MODULE MtdOobProviderRead ----
\* SPDX-License-Identifier: GPL-2.0-or-later
EXTENDS Naturals, Sequences
CONSTANTS Requests, Mutation
VARIABLES r, s
vars == <<r, s>>
Min(a,b) == IF a < b THEN a ELSE b
Origin == r.outer + r.inner
W == 8
Free == <<0,1,2,3,4,5,6,15>>
A == IF r.auto THEN Len(Free) ELSE 16
Physical(i) == IF r.auto THEN Free[i+1] ELSE i
Wanted(i) ==
    <<(Origin+r.at) \div W + (r.off+i) \div A, Physical((r.off+i) % A)>>

Init == /\ r \in {Requests[i] : i \in DOMAIN Requests}
        /\ s = [pos |-> r.at, off |-> r.off, data |-> r.data, copied |-> <<>>,
                resultStart |-> r.at]
ReadPage ==
    /\ Len(s.copied) < r.count
    /\ LET base == Origin+s.pos
           col == IF Mutation = "data-as-oob" /\ r.one /\ Len(s.copied) = 0
                  THEN (base+s.off) % 16 ELSE s.off
           left == r.count-Len(s.copied)
           n == IF Mutation = "original-length" /\ r.one
                THEN Min(A-col,r.count) ELSE Min(A-col,left)
           data == Min(s.data,W-(base%W))
           values == [j \in 1..n |-> <<base \div W,
                       IF Mutation = "physical-auto" /\ ~r.one THEN col+j-1
                       ELSE Physical(col+j-1)>>]
           nextCol == IF Mutation = "relative-page" THEN s.pos%W ELSE base%W
       IN /\ s' = [s EXCEPT !.copied = @ \o values, !.data = @-data,
                   !.resultStart = @+data, !.off = 0, !.pos = @+(W-nextCol)]
          /\ UNCHANGED r
Done == Len(s.copied) >= r.count
Next == ReadPage \/ (Done /\ UNCHANGED vars)
Spec == Init /\ [][Next]_vars /\ WF_vars(ReadPage)
Terminates == <>Done
NoOvercount == Len(s.copied) <= r.count
ByteIdentity == \A j \in 1..Len(s.copied): s.copied[j] = Wanted(j-1)
ReturnedStart == s.resultStart = r.at + r.data - s.data
====
