# Return short reads from inherited stdin

A redirected filter needs bytes from guest handle 0, not a path or access to host descriptors. Give [INT 21h/AH=3Fh](../architecture/runtime.md#counted-stdin) one synchronous transfer into the fully checked guest destination. Unlike the program reader, never close the stream or wait to fill the request: a pipe writer may be waiting for the guest’s reply.

Checking the full request before I/O avoids consuming irretrievable bytes for an invalid destination, even if a short reply would fit. Reading directly avoids a second buffer of up to 65,535 bytes on a memory-constrained host. Once the host has been called, stream position and any bytes already deposited cannot be rolled back. Stop on failure or an impossible count without publishing AX/CF: returning EOF could silently truncate a filter’s output. Only a bad guest handle returns a DOS error, as for [counted stdout](0005-counted-stdout.md).
