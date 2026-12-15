/*
 * Included first in every source file of QNX's Raspberry Pi 4 SPI driver
 * (qcc -include) when `make bsp` builds it for GhostBoard.
 *
 * The driver's files are QNX's, unchanged. Where they touch the hardware,
 * they do it through seven calls: in32() and out32() for the controller's
 * registers, mmap() and munmap() to map them, and InterruptAttachEvent(),
 * InterruptUnmask() and InterruptDetach() for its interrupt. This header
 * sends those seven to src/bsp/spi.c, GhostBoard's model of the BCM2711's
 * SPI controller, instead of to a chip. The driver also asks the DMA
 * library for its functions (get_dmafuncs()); spi.c gives it DMA channels
 * that move bytes between memory and the model's FIFOs, as the BCM2711's DMA
 * engine does for the SPI.
 *
 * SPDX-FileCopyrightText: 2026 Mohit Rawat
 * SPDX-License-Identifier: Apache-2.0
 */
#ifndef GB_SPI_SHIM_H
#define GB_SPI_SHIM_H

/* The system's own declarations come first, so the definitions below win
 * when the driver includes these headers again. */
#include <hw/inout.h>
#include <stddef.h>
#include <stdint.h>
#include <sys/mman.h>
#include <sys/neutrino.h>
#include <sys/types.h>

uint32_t gb_spi_in32(uintptr_t addr);
void     gb_spi_out32(uintptr_t addr, uint32_t value);
void    *gb_spi_mmap(void *addr, size_t len, int prot, int flags, int fd, off_t off);
int      gb_spi_munmap(void *addr, size_t len);
int      gb_spi_irq_attach_event(int intr, const struct sigevent *event, unsigned flags);
int      gb_spi_irq_unmask(int intr, int id);
int      gb_spi_irq_detach(int id);

#ifndef GB_SPI_MODEL
#undef mmap
#undef munmap
#define in32(addr)                                gb_spi_in32(addr)
#define out32(addr, value)                        gb_spi_out32((addr), (value))
#define mmap(addr, len, prot, flags, fd, off)     gb_spi_mmap((addr), (len), (prot), (flags), (fd), (off))
#define munmap(addr, len)                         gb_spi_munmap((addr), (len))
#define InterruptAttachEvent(intr, event, flags)  gb_spi_irq_attach_event((intr), (event), (flags))
#define InterruptUnmask(intr, id)                 gb_spi_irq_unmask((intr), (id))
#define InterruptDetach(id)                       gb_spi_irq_detach(id)
#endif

#endif
