--------------------------- MODULE MtdDocg3Bch ----------------------------
\* SPDX-License-Identifier: GPL-2.0-or-later
\* Routing a decoded bit position, not computing a BCH syndrome.
EXTENDS Integers, Sequences
CONSTANT Mutation
VARIABLES bit, mode, pc, actual
vars == <<bit,mode,pc,actual>>
Init == /\ bit \in 0..(527*8-1) /\ mode \in {"place","auto","raw"}
        /\ pc="decode" /\ actual = <<>>
Route ==
    /\ pc="decode" /\ UNCHANGED <<bit,mode>> /\ pc'="done"
    /\ LET byte == bit \div 8
           lane == byte-512
           out == IF mode="raw" \/ byte>=520 THEN <<>>
                  ELSE IF byte<512 THEN <<"data",byte>>
                  ELSE IF mode="place" \/ lane<7 THEN <<"oob",lane>> ELSE <<>>
       IN actual'=IF Mutation="copy-before-correction" /\ byte>=512 THEN <<>>
                  ELSE IF Len(out)=0 THEN <<>> ELSE Append(out,7-(bit%8))
Done == pc="done" /\ UNCHANGED vars
Next == Route \/ Done
Spec == Init /\ [][Next]_vars /\ WF_vars(Route)
Terminates == <> (pc="done")
CorrectOutput ==
    pc="done" =>
        LET maskBit == 7-(bit%8)
        IN CASE mode="raw" \/ bit>=4160 -> actual = <<>>
             [] bit<4096 -> actual = <<"data",bit \div 8,maskBit>>
             [] bit<4152 \/ mode="place" -> actual = <<"oob",(bit-4096) \div 8,maskBit>>
             [] OTHER -> actual = <<>>
=============================================================================
