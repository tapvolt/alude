# 0050 — Export a private Linux snapshot offline

Keep [the record interface](0041-cli-catalog.md) as the only handoff.
The user supplies a trusted local working directory and one stable synthetic
child. Concurrent mutation, hostile filesystems and changing mounts are
outside this contract. The exporter neither creates a snapshot nor verifies
immutability. Keep output outside the selected tree.

Require Linux openat2 beneath the starting directory with no links or
mount transitions. Check statx mount IDs even for regular files because
same-device bind mounts can share device numbers. Refuse unavailable checks.
Only directories are opened. Reject multiply linked files and repeated
directory inodes. Metadata includes logical byte size even for sparse files.

Sort siblings by unsigned ASCII spelling, including the dot. Assign IDs
breadth first and validate each batch with dos_drive_valid before descending.
No locale folding or alias generation. There are at most 65 directories
including root, 64 records and two dot entries per directory. These bounds
cover returned entries and storage, not filesystem latency. Validate before
printing. A failed output stream may leave a prefix, so require success
before using the line. The Linux-only link discards unrelated guest search
code with section garbage collection to reuse the validator unchanged.
