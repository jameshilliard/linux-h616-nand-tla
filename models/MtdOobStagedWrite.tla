---- MODULE MtdOobStagedWrite ----
\* SPDX-License-Identifier: GPL-2.0-or-later
EXTENDS Naturals, Sequences
CONSTANTS Scripts, Mutation
VARIABLES r, s
vars == <<r,s>>
Pages == 0..3
Empty == [p |-> 4, tag |-> 0]
Max(a,b) == IF a>b THEN a ELSE b
Op == r.ops[s.i]
End == s.i > Len(r.ops)
ExplicitStage(o) == o.d=0 /\ o.o=1 /\ o.at \in r.staged
Bad(o) == ~ExplicitStage(o) /\
          \E p \in Pages: p >= o.at+o.d /\ p < o.at+o.o /\ p \in r.staged
Touched(o,p) == p >= o.at /\ p < o.at+Max(o.d,o.o)
Value(o,p,pending) == IF p < o.at+o.o THEN o.tag+p-o.at
                       ELSE IF pending.p=p THEN pending.tag ELSE 0
ExpectedStore(o) == [p \in Pages |->
    IF Bad(o) \/ ExplicitStage(o) \/ ~Touched(o,p) THEN s.refstore[p]
    ELSE Value(o,p,s.refslot)]
ExpectedSlot(o) ==
    IF Bad(o) THEN s.refslot
    ELSE IF ExplicitStage(o) THEN [p |-> o.at, tag |-> o.tag]
    ELSE IF Touched(o,s.refslot.p) THEN Empty ELSE s.refslot
Init == /\ r \in {Scripts[i] : i \in DOMAIN Scripts}
        /\ s = [i |-> 1, phase |-> "enter", j |-> 0, slot |-> Empty, refslot |-> Empty,
                store |-> [p \in Pages |-> 0], refstore |-> [p \in Pages |-> 0],
                failed |-> FALSE, lastOK |-> TRUE]
Enter ==
    /\ ~End /\ s.phase="enter"
    /\ LET reject == Bad(Op) /\ Mutation # "admit-staged-tail"
       IN s' = [s EXCEPT !.phase = IF reject THEN "finish" ELSE "io",
                         !.j = 0, !.failed = reject]
    /\ UNCHANGED r
IO ==
    /\ ~End /\ s.phase="io"
    /\ LET o == Op
           p == o.at+s.j
           stage == s.j >= o.d /\ p \in r.staged
           bytes == IF Mutation="prefer-stale" /\ s.slot.p=p THEN s.slot.tag
                    ELSE Value(o,p,s.slot)
           after == IF stage THEN [p |-> p, tag |-> o.tag+s.j]
                    ELSE IF s.slot.p=p /\ Mutation # "keep-slot" THEN Empty ELSE s.slot
       IN s' = [s EXCEPT !.slot = after,
                   !.store[p] = IF stage THEN @ ELSE bytes, !.j = @+1,
                   !.phase = IF s.j+1=Max(o.d,o.o) THEN "finish" ELSE "io"]
    /\ UNCHANGED r
Finish ==
    /\ ~End /\ s.phase="finish"
    /\ s' = [s EXCEPT !.refstore = ExpectedStore(Op), !.refslot = ExpectedSlot(Op),
               !.lastOK = (s.failed=Bad(Op)), !.phase = "enter", !.i = @+1]
    /\ UNCHANGED r
Next == Enter \/ IO \/ Finish \/ (End /\ UNCHANGED vars)
Spec == Init /\ [][Next]_vars /\ WF_vars(Enter) /\ WF_vars(IO) /\ WF_vars(Finish)
Terminates == <>End
NoPartialProgram == (s.phase="enter" \/ (~End /\ Bad(Op))) => s.store=s.refstore
SlotOwnership == s.phase="enter" => s.slot=s.refslot
ReportedStatus == s.lastOK
====
