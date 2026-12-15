# GhostBoard build.
#
#   make            build the QNX binaries (needs the QNX SDP 8.0 environment)
#   make test       build and run the host unit tests (plain gcc, no QNX needed)
#   make samples    build QNX's official hardware samples, unmodified
#   make realchips  check the part models against recordings of physical chips
#   make bsp        build QNX's own Raspberry Pi 4 I2C and SPI drivers to run on GhostBoard
#   make clean
#
# Before the first QNX build:   source ~/qnx800/qnxsdp-env.sh
#                               tools/fetch-third-party.sh
#
# SPDX-FileCopyrightText: 2026 Mohit Rawat
# SPDX-License-Identifier: Apache-2.0

ARCH    ?= x86_64
OUT     := build/$(ARCH)
HOSTOUT := build/host
GEN     := build/gen
HCS     := third_party/hcs

QCC     := qcc -Vgcc_nto$(ARCH)
CFLAGS  := -std=gnu11 -O2 -g -Wall -Wextra -Werror -Iinclude
QINC    := -I$(HCS)/common/system/gpio

CORE_SRC  := $(wildcard src/core/*.c) $(wildcard src/parts/*.c)
CORE_OBJ  := $(patsubst src/%.c,$(OUT)/obj/%.o,$(CORE_SRC))
GHOSTD_SRC := $(wildcard src/ghostd/*.c)
GHOSTD_OBJ := $(patsubst src/%.c,$(OUT)/obj/%.o,$(GHOSTD_SRC)) $(OUT)/obj/web_index.o

.PHONY: all test samples clean check-env fuzz realchips bsp bsp-cov
all: check-env $(OUT)/ghostd $(OUT)/i2c-ghost $(OUT)/spi-ghost

check-env:
	@test -n "$$QNX_HOST" || { echo "QNX environment not set. Run: source ~/qnx800/qnxsdp-env.sh"; exit 1; }
	@test -f $(HCS)/common/system/gpio/sys/rpi_gpio.h || { echo "Missing third-party headers. Run: tools/fetch-third-party.sh"; exit 1; }

$(OUT)/obj/%.o: src/%.c include/gb.h include/gb_ipc.h
	@mkdir -p $(dir $@)
	$(QCC) $(CFLAGS) $(QINC) -c $< -o $@

# The bench page is compiled into ghostd so the target needs one file, not a web root.
$(GEN)/web_index.c: web/index.html tools/embed.sh
	@mkdir -p $(GEN)
	tools/embed.sh web/index.html gb_web_index > $@

$(OUT)/obj/web_index.o: $(GEN)/web_index.c
	@mkdir -p $(dir $@)
	$(QCC) $(CFLAGS) -c $< -o $@

$(OUT)/ghostd: $(CORE_OBJ) $(GHOSTD_OBJ)
	$(QCC) -o $@ $^ -lsocket -lm

# The DDK libraries carry main(): each driver is its own process, as on real hardware.
$(OUT)/i2c-ghost: $(OUT)/obj/i2c-ghost/i2c_ghost.o
	$(QCC) -o $@ $^ -li2c-master -lsecpol

$(OUT)/spi-ghost: $(OUT)/obj/spi-ghost/spi_ghost.o
	$(QCC) -o $@ $^ -lio-spi -lsecpol -lslog2

# QNX's own Raspberry Pi 4 I2C driver, i2c-bcm2711, built from QNX's source
# (tools/fetch-bsp.sh downloads it and checks every file's SHA-256), unchanged,
# on GhostBoard's model of the Pi's I2C controller (src/bsp). The -fixed build
# has src/bsp/fixes.patch applied.
BSP     := build/bsp
BSP_SRC := bus_speed.c fini.c info.c init.c lib.c options.c recv.c send.c slave_addr.c version.c wait.c

bsp: check-env $(OUT)/i2c-bcm2711 $(OUT)/i2c-bcm2711-fixed $(OUT)/spi-bcm2711 $(OUT)/spi-bcm2711-fixed

$(BSP)/i2c/wait.c: tools/fetch-bsp.sh
	tools/fetch-bsp.sh $(BSP)
	@touch $@

$(BSP)/fixed/wait.c: $(BSP)/i2c/wait.c src/bsp/fixes.patch
	rm -rf $(BSP)/fixed && cp -r $(BSP)/i2c $(BSP)/fixed
	patch -s -d $(BSP)/fixed -p1 < src/bsp/fixes.patch

$(OUT)/i2c-bcm2711: $(BSP)/i2c/wait.c $(OUT)/obj/bsp/bsc.o src/bsp/bsc_shim.h
	$(QCC) -std=gnu11 -O2 -g -include src/bsp/bsc_shim.h -I$(BSP)/include -o $@ \
		$(addprefix $(BSP)/i2c/,$(BSP_SRC)) $(OUT)/obj/bsp/bsc.o -li2c-master -lsecpol

$(OUT)/i2c-bcm2711-fixed: $(BSP)/fixed/wait.c $(OUT)/obj/bsp/bsc.o src/bsp/bsc_shim.h
	$(QCC) -std=gnu11 -O2 -g -include src/bsp/bsc_shim.h -I$(BSP)/include -o $@ \
		$(addprefix $(BSP)/fixed/,$(BSP_SRC)) $(OUT)/obj/bsp/bsc.o -li2c-master -lsecpol

# QNX's own Raspberry Pi 4 SPI driver, spi-bcm2711, the same way, on
# GhostBoard's model of the Pi's SPI controller (src/bsp/spi.c). It links
# io-spi like any io-spi driver. In place of the BCM2711 DMA library,
# spi.c's get_dmafuncs() gives it DMA channels that serve the model's FIFOs.
# The -fixed build has src/bsp/spi-fixes.patch applied.
BSP_SPI_SRC := config.c devinfo.c dma.c drvinfo.c fini.c init.c intr.c setcfg.c wait.c xfer.c

$(BSP)/spi/xfer.c: tools/fetch-bsp.sh
	tools/fetch-bsp.sh $(BSP)
	@touch $@

$(BSP)/spi-fixed/xfer.c: $(BSP)/spi/xfer.c src/bsp/spi-fixes.patch
	rm -rf $(BSP)/spi-fixed && cp -r $(BSP)/spi $(BSP)/spi-fixed
	patch -s -d $(BSP)/spi-fixed -p1 < src/bsp/spi-fixes.patch

$(OUT)/spi-bcm2711: $(BSP)/spi/xfer.c $(OUT)/obj/bsp/spi.o src/bsp/spi_shim.h
	$(QCC) -std=gnu11 -O2 -g -include src/bsp/spi_shim.h -I$(BSP)/include -o $@ \
		$(addprefix $(BSP)/spi/,$(BSP_SPI_SRC)) $(OUT)/obj/bsp/spi.o -lio-spi -lslog2 -lsecpol

$(OUT)/spi-bcm2711-fixed: $(BSP)/spi-fixed/xfer.c $(OUT)/obj/bsp/spi.o src/bsp/spi_shim.h
	$(QCC) -std=gnu11 -O2 -g -include src/bsp/spi_shim.h -I$(BSP)/include -o $@ \
		$(addprefix $(BSP)/spi-fixed/,$(BSP_SPI_SRC)) $(OUT)/obj/bsp/spi.o -lio-spi -lslog2 -lsecpol

# Coverage builds of the same two drivers, for tests/bsp/cov.py: QNX's
# source unchanged, compiled with gcov's counters, which src/bsp/cov.c writes
# when the driver is stopped. `ghost deploy` never installs them. Keep -O2,
# as in the normal builds: at -O0 the SPI driver is slow enough under QEMU
# to miss its own short transfer timeouts, and QNX's MAX7219 sample fails.
COV := $(OUT)/cov

bsp-cov: check-env $(COV)/i2c-bcm2711 $(COV)/spi-bcm2711

$(COV)/cov.o: src/bsp/cov.c
	@mkdir -p $(COV)
	$(QCC) -std=gnu11 -O2 -c -o $@ $<

$(COV)/i2c-%.o: $(BSP)/i2c/wait.c src/bsp/bsc_shim.h
	@mkdir -p $(COV)
	$(QCC) -std=gnu11 -O2 -g -fprofile-arcs -ftest-coverage -include src/bsp/bsc_shim.h -I$(BSP)/include \
		-c -o $@ $(BSP)/i2c/$*.c

$(COV)/spi-%.o: $(BSP)/spi/xfer.c src/bsp/spi_shim.h
	@mkdir -p $(COV)
	$(QCC) -std=gnu11 -O2 -g -fprofile-arcs -ftest-coverage -include src/bsp/spi_shim.h -I$(BSP)/include \
		-c -o $@ $(BSP)/spi/$*.c

$(COV)/i2c-bcm2711: $(addprefix $(COV)/i2c-,$(BSP_SRC:.c=.o)) $(COV)/cov.o $(OUT)/obj/bsp/bsc.o
	$(QCC) -fprofile-arcs -o $@ $^ -li2c-master -lsecpol

$(COV)/spi-bcm2711: $(addprefix $(COV)/spi-,$(BSP_SPI_SRC:.c=.o)) $(COV)/cov.o $(OUT)/obj/bsp/spi.o
	$(QCC) -fprofile-arcs -o $@ $^ -lio-spi -lslog2 -lsecpol

samples: check-env
	tools/build-samples.sh $(ARCH)

# Host tests: the core and every part model, compiled natively.
HOST_CFLAGS := -std=gnu11 -O1 -g -Wall -Wextra -Werror -Iinclude -fsanitize=address,undefined
test: $(HOSTOUT)/test_parts
	$(HOSTOUT)/test_parts
	python3 tools/why.py --self-test

$(HOSTOUT)/test_parts: tests/host/test_parts.c $(CORE_SRC) include/gb.h
	@mkdir -p $(HOSTOUT)
	gcc $(HOST_CFLAGS) -o $@ tests/host/test_parts.c $(CORE_SRC) -lm

# The part models against logic-analyzer recordings of physical chips
# (downloaded on first use, see tests/realchips/run.py).
realchips: $(HOSTOUT)/replay
	python3 tests/realchips/run.py $(HOSTOUT)/replay build/realchips.md

$(HOSTOUT)/replay: tests/realchips/replay.c $(CORE_SRC) include/gb.h
	@mkdir -p $(HOSTOUT)
	gcc $(HOST_CFLAGS) -o $@ tests/realchips/replay.c $(CORE_SRC) -lm

clean:
	rm -rf build

# Fuzzing (needs clang): random bus traffic and inputs against every part model.
FUZZ_SECONDS ?= 60
fuzz: $(HOSTOUT)/fuzz_parts
	mkdir -p build/fuzz-corpus
	$(HOSTOUT)/fuzz_parts -max_total_time=$(FUZZ_SECONDS) -max_len=4096 -print_final_stats=1 build/fuzz-corpus

$(HOSTOUT)/fuzz_parts: tests/fuzz/fuzz_parts.c $(CORE_SRC) include/gb.h
	@mkdir -p $(HOSTOUT)
	clang -std=gnu11 -O1 -g -Iinclude -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=all -o $@ tests/fuzz/fuzz_parts.c $(CORE_SRC) -lm
