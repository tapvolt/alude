#ifndef ALUDE_DOCUMENT_H
#define ALUDE_DOCUMENT_H

#include "cpu.h"
enum { DOCUMENT_LIMIT = 16384 };
typedef struct {
    uint8_t data[DOCUMENT_LIMIT + 1];
    uint16_t size, pos;
    unsigned writable, access, dirty, saved;
} Document;

/* AH=3C/3D, or 3F/40/42 on a validated document handle.
 * Returns zero or a DOS error number. Never accepts a host pathname. */
unsigned document_io(Document *file, GuestMemory *m, Cpu *cpu, unsigned handle);
#endif
