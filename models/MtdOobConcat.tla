---------------------------- MODULE MtdOobConcat ----------------------------
\* SPDX-License-Identifier: GPL-2.0-or-later
\* Four pages on two members. Compare the member walker against an explicit
\* sequence of physical (page, spare-column) coordinates, independent of it.
EXTENDS Integers, Sequences
CONSTANTS Requests, Mutation
VARIABLES r, s
vars == <<r,s>>
Min(a,b) == IF a<b THEN a ELSE b
Capacity(p) == IF p<2 THEN r.first ELSE r.second
Page(p) == [k \in 1..Capacity(p) |-> <<p,k-1>>]
Medium == Page(0) \o Page(1) \o Page(2) \o Page(3)
Prefix == Len(SelectSeq(Medium,LAMBDA b: b[1]<r.page))
Want == SubSeq(Medium,Prefix+r.off+1,Prefix+r.off+r.oob)
Fits == r.page+r.data<=4 /\ (r.oob=0 \/ (r.off<Capacity(r.page) /\ Prefix+r.off+r.oob<=Len(Medium)))
Init == /\ r \in {Requests[i]:i \in 1..Len(Requests)}
        /\ s=[pc |-> "admit", p |-> r.page, off |-> r.off, left |-> r.oob,
              data |-> r.data, done |-> <<>>, calls |-> 0]
Admit ==
    /\ s.pc="admit" /\ UNCHANGED r
    /\ LET a == IF r.page<2 THEN (2-r.page)*r.first+2*r.second
                ELSE (4-r.page)*r.second
           n == IF Mutation="first-only" THEN (4-r.page)*r.first ELSE a
           ok == r.page+r.data<=4 /\ (r.oob=0 \/ (r.off<Capacity(r.page) /\ r.oob+r.off<=n))
       IN s'=[s EXCEPT !.pc=IF ok THEN "transfer" ELSE "reject"]
Transfer ==
    /\ s.pc="transfer" /\ UNCHANGED r
    /\ IF s.p=4 THEN s'=[s EXCEPT !.pc="reject"]
       ELSE LET w == Capacity(s.p)
                memberEnd == IF s.p<2 THEN 2 ELSE 4
                stop == IF Mutation="offer-whole-member" \/ s.left=0 THEN memberEnd
                        ELSE IF s.off#0 THEN s.p+1
                        ELSE IF s.data>0 THEN Min(memberEnd,s.p+s.data)
                        ELSE memberEnd
                d == Min(s.data,stop-s.p)
                n == IF s.left=0 THEN 0 ELSE Min(s.left,(stop-s.p)*w-s.off)
                \* A combined OneNAND or raw NAND read stops on its last data page.
                got == IF d=0 \/ n=0 THEN n ELSE Min(n,d*w-s.off)
                bytes == [i \in 1..got |-> <<s.p+(s.off+i-1) \div w,(s.off+i-1)%w>>]
                end == got<n \/ (got=s.left /\ d=s.data) \/ (Mutation="stop-at-data" /\ d>0)
            IN s'=[s EXCEPT !.pc=IF end THEN "ok" ELSE "transfer", !.p=stop,
                            !.off=0, !.data=@-d, !.left=@-got, !.done=@ \o bytes, !.calls=@+1]
Done == s.pc \in {"ok","reject"} /\ UNCHANGED vars
Next == Admit \/ Transfer \/ Done
Spec == Init /\ [][Next]_vars /\ WF_vars(Admit) /\ WF_vars(Transfer)
Terminates == <> (s.pc \in {"ok","reject"})
Admission == ~Fits => s.calls=0
Complete == s.pc \in {"reject","ok"} => ((s.pc="ok")=Fits /\ (Fits => s.done=Want /\ s.data=0))
=============================================================================
