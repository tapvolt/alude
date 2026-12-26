# 0030 — Unavailable firmware date for DOS data reads

The isolated TEE startup probe compared the first date byte at F000:FFF5 with ASCII zero. A single synthetic zero took the unsigned below branch but the next byte faulted. With eight zero bytes the probe read every byte twice, took the branch eight times and reached DOS function 63h. This evidence covers one redirected input.

Use eight binary zero bytes to signal an unavailable date without exposing host firmware or inventing a calendar value. Limit this fallback to valid DOS byte data reads at linear FFFF5h through FFFFCh after checked RAM lookup. Keep the four display geometry bytes available under the existing rules. A guest requiring a valid date can still reject this sentinel. Adjacent ROM, machine identification, instruction fetch, word reads, writes and DOS buffers gain no access.
