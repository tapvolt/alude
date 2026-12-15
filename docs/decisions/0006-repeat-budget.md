# Charge REP MOVSB by the byte

Charging only for opcode fetch would let one `REP MOVSB` copy up to 65,535 bytes for one unit of the [COM budget](0002-bounded-com-control-flow.md). Count the fetch as the first byte (or the entire zero-count operation) and charge before each additional byte, so even a short remaining budget buys predictable progress. On exhaustion mid-copy, retain completed writes and index updates, leave CX counting the remaining bytes and report IP at the prefix; exact completion leaves IP after `A4`.
