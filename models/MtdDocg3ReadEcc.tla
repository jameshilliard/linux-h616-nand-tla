------------------------- MODULE MtdDocg3ReadEcc --------------------------
\* SPDX-License-Identifier: GPL-2.0-or-later
\* The backend reports the maximum corrected bits in a single page, not
\* their sum or the last page's result. An I/O or ECC failure stops a read.
EXTENDS Integers, Sequences
CONSTANTS Requests, Mutation
VARIABLES r,s
vars == <<r,s>>
Max(a,b) == IF a>b THEN a ELSE b
Init == /\ r \in {Requests[i]:i \in 1..Len(Requests)}
        /\ s=[n |-> 0, peak |-> 0, result |-> 0, done |-> FALSE]
Page ==
    /\ ~s.done /\ UNCHANGED r
    /\ LET value == r[s.n+1]
           peak == Max(s.peak,value)
           ret == IF value<0 \/ Mutation="last-page" THEN value ELSE peak
       IN s'=[s EXCEPT !.n=@+1,!.peak=peak,!.result=ret,!.done=value<0 \/ s.n+1=Len(r)]
Next == Page \/ (s.done /\ UNCHANGED vars)
Spec == Init /\ [][Next]_vars /\ WF_vars(Page)
Terminates == <>s.done
Result ==
    LET values == {r[i]:i \in 1..s.n} \cup {0}
        greatest == CHOOSE v \in values: \A n \in values: n<=v
    IN s.done => /\ s.peak=greatest
                 /\ s.result=(IF r[s.n]<0 THEN r[s.n] ELSE greatest)
                 /\ \A i \in 1..(s.n-1): r[i]>=0
==========================================================================
