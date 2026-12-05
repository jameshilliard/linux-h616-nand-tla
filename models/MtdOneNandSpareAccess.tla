------------------------- MODULE MtdOneNandSpareAccess -------------------------
\* SPDX-License-Identifier: GPL-2.0-or-later
\* Two data pages, an optional shorter OOB stream and a word-wide spare RAM.
EXTENDS Naturals, Sequences
CONSTANTS Requests, Mutation
VARIABLES r,s
vars == <<r,s>>
Width == 8
Cap == IF r.auto THEN 4 ELSE Width
Min(a,b) == IF a < b THEN a ELSE b
Init == /\ r \in {Requests[i] : i \in DOMAIN Requests}
        /\ s = [page |-> 0, done |-> 0, user |-> FALSE, amount |-> 0,
                busCol |-> 0, busLen |-> 0, erased |-> FALSE]
Page ==
    /\ s.page < 2 /\ UNCHANGED r
    /\ LET left == r.count - s.done
           user == IF Mutation = "pointer-only" THEN r.ptr ELSE left > 0
           col == IF s.page = 0 THEN r.off ELSE 0
           n == IF left>0 THEN Min(left, Cap-col) ELSE 0
           direct == Mutation = "direct-partial" /\ ~r.auto /\ ~r.write /\ user
       IN s' = [page |-> s.page+1, done |-> s.done+n, user |-> user, amount |-> n,
                busCol |-> IF direct THEN col ELSE 0,
                busLen |-> IF direct THEN n ELSE IF r.write \/ user THEN Width ELSE 0,
                erased |-> r.write /\ n=0]
Next == Page \/ (s.page=2 /\ UNCHANGED vars)
Spec == Init /\ [][Next]_vars /\ WF_vars(Page)
Terminates == <>(s.page=2)
WordWindow == s.busCol % 2 = 0 /\ s.busCol+s.busLen <= Width
EmptySpare == s.page=0 \/
    (s.amount=0 => /\ ~s.user
                   /\ IF r.write THEN s.erased /\ s.busLen=Width ELSE s.busLen=0)
Complete == s.page=2 => s.done=r.count
==============================================================================
