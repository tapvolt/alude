# 0029 — Per-launch DOS stream aliases

Redirected MORE reached INT 21h/AH=45h. A filter may save its input,
close slot 0 and replace it with a duplicate of handle 2. A fixed BX
comparison would lose the saved input. The [original COM probe](../../tests/fixtures/handles.asm)
exercises this sequence with two independent reads from one redirected stream.

Use a private 20-byte table in `com_run`, initialised on every launch.
Twenty slots bound the cost to a small fixed allocation and a scan of at
most twenty entries. Each byte names a stream class. All aliases of input
share the same host input cursor and all output aliases call the same writer.
Closing or replacing a guest slot just changes a byte. The host owns both
streams for their entire lifetime, so aliases need no host close, reference
count, extra buffer or allocator.

Handle 2 starts as an opaque identity. It can be saved or restored while
retaining invalid-handle results for counted I/O. This keeps the SORT
warning attempt on the existing error path. Handles 3 and 4 start free,
with no AUX or printer device. The PSP stays as initialised by the loader:
bytes at 0018h and the table fields at 0032h and 0034h remain ordinary guest
storage. Programs inspecting or rewriting a DOS job file table, inheriting
handles across EXEC, or querying console devices need separate work.

The [service contract](../architecture/runtime.md#redirected-stream-handles)
covers counted transfers only. AH=02h and AH=09h still use the existing
character and string output path. There is no descriptor translation, file
opening, drive mapping, seeking or access to the host error stream.
