# 38. Enter explicitly installed software interrupt handlers

The redirected awk COUNT case installed a shared handler with DOS AH=25h,
then issued `CD 37`. The interpreter stopped even though AH=35h could
return the installed address. Use the [per-run vector records](0014-vector-storage.md)
for ordinary software calls. Keep the runtime service boundary for 1Ah,
20h and 21h, including their unsupported functions. This maintains the
existing exit, clock and DOS contracts even when a program saves and
replaces these slots.

Resolve a pair by value before any write. Reject an implicit or restored
`F000:00nn` default. An unmapped handler keeps the unsupported interrupt
diagnostic. Accept mapped aliases without normalising CS:IP. This policy
permits guest code to interpret its own inline data, while keeping vector
storage separate from address zero and from host services.

The CPU owns the [checked frame](../architecture/runtime.md#guest-interrupt-vectors).
Checking each push separately as it commits could expose a partial frame.
Instead obtain three bounded word spans before writing any of them. The
handler can nest, change its saved return or execute IRET within the original
budget. A valid target can overlap the frame, so fetch its current bytes
only at the next step.

The scope is explicit software INT imm8 only. Hardware IRQs, exception
delivery, TF traps, interrupt chaining into host code and floating-point
results remain outside this decision. Entering a guest handler alone
does not establish a successful application result.
