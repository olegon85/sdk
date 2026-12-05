/* Copyright (C) 2026 Oleg

This program is free software; you can redistribute it and/or modify it
under the terms of the GNU General Public License as published by the
Free Software Foundation; either version 3, or (at your option) any
later version.

This program is distributed in the hope that it will be useful, but
WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; see the file COPYING. If not, see
<http://www.gnu.org/licenses/>.  */

/*  Safe reads of a system module image from payload memory, measured on
 *  FW 13.60 (PS5 Pro) with libSceGnmDriver.sprx:
 *   - kernel_dynlib_handle() needs pid=0 and the exact ".sprx" name.
 *   - entry_addr == mapbase_addr, init_addr == mapbase+0x10.
 *   - The loaded image has NO ELF header (bytes at base are 0xcc fill)
 *     and no symbol-name table: names live in kernel tables, so exports
 *     can only be probed with kernel_dynlib_dlsym(), never enumerated
 *     from user memory.
 *   - Pages must be mprotect()ed R+X before the first read; msync()
 *     reports success beyond the real mapping end (fault at base+0x24000
 *     for this module, window [-0x8000,+0x24000)), so it cannot guard a
 *     scan.
 *   - Do NOT install a SIGSEGV handler here: elfldr owns the trap
 *     handling and dlopen() hangs once its handler is replaced.
 */

#include <dlfcn.h>
#include <errno.h>
#include <ps5/kernel.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>


int
main(void) {
  static const char* name = "libSceGnmDriver.sprx";
  uintptr_t base;
  uint32_t mod = 0;
  void* handle;
  int rc;

  if(!(handle = dlopen(name, RTLD_NOW))) {
    printf("dlopen(%s) failed: %s\n", name, dlerror());
    return -1;
  }
  /* A non-null handle does not prove a clean init: the Gnm driver prints
   * "Get CU Mask Fails" under a bare payload yet still returns a handle. */
  printf("dlopen(%s) ok\n", name);

  if((rc = kernel_dynlib_handle(0, name, &mod))) {
    printf("kernel_dynlib_handle() rc=0x%x\n", rc);
    return -1;
  }

  base = (uintptr_t)kernel_dynlib_mapbase_addr(0, mod);
  printf("mapbase=0x%lx entry=0x%lx init=0x%lx\n",
         (unsigned long)base,
         (unsigned long)kernel_dynlib_entry_addr(0, mod),
         (unsigned long)kernel_dynlib_init_addr(0, mod));

  errno = 0;
  if(mprotect((void*)(base & ~0xfffUL), 0x400000, PROT_READ | PROT_EXEC)) {
    printf("mprotect() errno=%d\n", errno);
    return -1;
  }

  /* No ELF magic anywhere inside the mapped window (measured): */
  printf("bytes at base: %02x %02x %02x %02x (no ELF magic)\n",
         ((unsigned char*)base)[0], ((unsigned char*)base)[1],
         ((unsigned char*)base)[2], ((unsigned char*)base)[3]);

  /* Exports resolve from kernel tables, not from the image: */
  printf("sceGnmDrawIndexAuto at base+0x%lx\n",
         (unsigned long)((kernel_dynlib_dlsym(0, mod, "sceGnmDrawIndexAuto") -
                          (long)base)));
  printf("sceGnmDispatchDirect at base+0x%lx\n",
         (unsigned long)((kernel_dynlib_dlsym(0, mod, "sceGnmDispatchDirect") -
                          (long)base)));

  return 0;
}
