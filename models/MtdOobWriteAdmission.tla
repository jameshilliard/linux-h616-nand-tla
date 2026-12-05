------------------------- MODULE MtdOobWriteAdmission -----------------------
\* SPDX-License-Identifier: GPL-2.0-or-later
\* Two two-page members, four data and two spare bytes per page. Compare
\* admission by member with an independent byte-by-byte, page-local oracle.
EXTENDS Naturals, FiniteSets
CONSTANTS Requests, Mutation
VARIABLES r, s
vars == <<r,s>>
Min(a,b) == IF a<b THEN a ELSE b
Pages == 0..3
D(p) == Cardinality({b \in r.at..(r.at+r.d-1) : b \div 4=p})
O(p) == Cardinality({b \in 0..(r.o-1) : r.at \div 4 + b \div 2=p})
Touched(p) == D(p)+O(p)>0
Explicit == r.d=0 /\ r.o=2 /\ r.at%4=0
PageOK(p) == p \div 2 \notin r.staged \/ ~Touched(p) \/
             (D(p) \in {0,4} /\ O(p) \in {0,2} /\ (D(p)>0 \/ Explicit))
Fits == r.at+r.d<=16 /\ r.o<=(4-r.at \div 4)*2
Valid == Fits /\ \A p \in Pages: PageOK(p)
MemberOK(i) ==
    LET at == IF r.at>i*8 THEN r.at ELSE i*8
        d == Min(r.at+r.d,(i+1)*8)-at
        oStart == (r.at \div 4)*2
        oAt == IF oStart>i*4 THEN oStart ELSE i*4
        o == Min(oStart+r.o,(i+1)*4)-oAt
        nd == IF d>0 THEN d ELSE 0
        no == IF o>0 THEN o ELSE 0
    IN i \notin r.staged \/ (nd=0 /\ no=0) \/
       (at%4=0 /\ nd%4=0 /\ no%2=0 /\
        (IF nd=0 THEN r.d=0 /\ no=r.o /\ no=2
         ELSE IF Mutation="equal-counts" /\ no>0 THEN no \div 2=nd \div 4
         ELSE no \div 2<=nd \div 4))
Init == /\ r \in {Requests[i]: i \in DOMAIN Requests}
        /\ s=[pc |-> "check", p |-> 0, submitted |-> {}]
Admit == /\ s.pc="check" /\ UNCHANGED r
         /\ s'=[s EXCEPT !.pc=IF Fits /\ (Mutation="late-check" \/ (MemberOK(0) /\ MemberOK(1)))
                              THEN "io" ELSE "reject"]
Page == /\ s.pc="io" /\ UNCHANGED r
        /\ IF s.p=4 THEN s'=[s EXCEPT !.pc="ok"]
           ELSE IF ~PageOK(s.p) THEN s'=[s EXCEPT !.pc="reject"]
           ELSE s'=[s EXCEPT !.submitted=IF Touched(s.p) THEN @ \cup {s.p} ELSE @, !.p=@+1]
Done == s.pc \in {"ok","reject"} /\ UNCHANGED vars
Next == Admit \/ Page \/ Done
Spec == Init /\ [][Next]_vars /\ WF_vars(Admit) /\ WF_vars(Page)
Terminates == <> (s.pc \in {"ok","reject"})
NoPartialProgram == ~Valid => s.submitted={}
Result == s.pc \in {"ok","reject"} =>
          ((s.pc="ok")=Valid /\ (Valid => s.submitted={p \in Pages: Touched(p)}))
=============================================================================
