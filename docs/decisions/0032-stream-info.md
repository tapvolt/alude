# 0032 — Classify redirected DOS streams

TEE queried handle 2 with INT 21h AX=4400h and tested bit 7 of DL. ALUDE treats each open virtual stream as redirected. Return the synthetic word DX=0000h with carry clear. This clears the character-device bit and offers no device capabilities. The low bits provide no usable drive identity. No drive lookup or host descriptor access occurs.

Use the same private slot lookup as [stream aliases](0029-stream-handles.md). A duplicate retains its class and a replacement takes the source class. An opaque slot can answer this query while counted reads and writes still fail. A closed or out-of-range handle sets carry and AX=6 and preserves DX. [Decision 0044](0044-set-stream-info.md) adds AX=4401h. Remaining subfunctions retain the unsupported stop.
