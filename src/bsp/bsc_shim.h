/*
 * Included first in every source file of QNX's Raspberry Pi 4 I2C driver
 * (qcc -include) when `make bsp` builds it for GhostBoard.
 *
 * The driver's files are QNX's, unchanged. Where they touch the hardware,
 * they do it through six calls: in32() and out32() for the controller's
 * registers, mmap_device_io() and munmap_device_io() to map them, and
 * InterruptAttachThread(), InterruptWait() and InterruptDetach() for its
 * interrupt. This header sends those six to src/bsp/bsc.c, GhostBoard's
 * model of the BCM2711's I2C controller, instead of to a chip.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef GB_BSC_SHIM_H
#define GB_BSC_SHIM_H

/* The system's own declarations come first, so the definitions below win
 * when the driver includes these headers again. */
#include <hw/inout.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/mman.h>
#include <sys/neutrino.h>

uint32_t  gb_bsc_in32(uintptr_t addr);
void      gb_bsc_out32(uintptr_t addr, uint32_t value);
uintptr_t gb_bsc_map(size_t len, uint64_t phys);
int       gb_bsc_unmap(uintptr_t base, size_t len);
int       gb_bsc_irq_attach(int intr, unsigned flags);
int       gb_bsc_irq_wait(int flags, const uint64_t *timeout);
int       gb_bsc_irq_detach(int id);

#ifndef GB_BSC_MODEL
#define in32(addr)                          gb_bsc_in32(addr)
#define out32(addr, value)                  gb_bsc_out32((addr), (value))
#define mmap_device_io(len, phys)           gb_bsc_map((len), (phys))
#define munmap_device_io(base, len)         gb_bsc_unmap((base), (len))
#define InterruptAttachThread(intr, flags)  gb_bsc_irq_attach((intr), (flags))
#define InterruptWait(flags, timeout)       gb_bsc_irq_wait((flags), (timeout))
#define InterruptDetach(id)                 gb_bsc_irq_detach(id)
#endif

#endif
