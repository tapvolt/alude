#ifndef ALUDE_DOS_SEARCH_H
#define ALUDE_DOS_SEARCH_H

#include "com.h"

/* Internal dispatch only. Validate the non-null drive once before startup.
 * The immutable table must stay separate from all guest-writable memory. */
int dos_drive_valid(const DosDrive *drive);
void dos_search_validated(Cpu *cpu, GuestMemory *memory, DosDta dta, const DosDrive *drive);

#endif
