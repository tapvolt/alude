# 0026 — Report an unavailable DOS collation table

The guest reports DOS 3.30. ALUDE has no guest NLS table to return for INT 21h AX=6506h. Return DOS invalid function (CF set, AX=1) for this exact request. This avoids exposing host locale data or inventing a guest far pointer. Other AH=65h subfunctions remain unsupported.

In the [SORT diagnostic](../research/sort-reference.md), this response triggered an attempted warning on handle 2 and a fallback that matched the four ASCII reference cases. DOS AH=40h currently accepts only handle 1, so the warning write returns invalid handle and the host sees no warning. These cases establish no ordering for accented characters or other code pages.
