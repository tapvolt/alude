#ifndef ALUDE_DOS_SEARCH_H
#define ALUDE_DOS_SEARCH_H

#include "com.h"

/* Internal dispatch only. Validate the non-null drive once before startup.
 * The immutable table must stay separate from all guest-writable memory. */
int dos_drive_valid(const DosDrive *drive);
/* Start cwd at zero and only change it via dos_chdir on this same drive. */
void dos_chdir(Cpu *cpu, const GuestMemory *memory, const DosDrive *drive, uint8_t *cwd);
const char *dos_getcwd(Cpu *cpu, GuestMemory *memory, const DosDrive *drive, unsigned cwd);
void dos_search_validated(Cpu *cpu, GuestMemory *memory, DosDta dta, const DosDrive *drive,
                          unsigned cwd);

#endif
