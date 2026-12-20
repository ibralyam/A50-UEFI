# make LOAD_ADDR=0x90000000   -> build/payload.bin (absolute-address flat binary, no header)
CONF ?= ../device/a50/device.conf
conf  = $(shell sed -n 's/^$(1)=\([^ \t\#]*\).*/\1/p' $(CONF) | head -n1)
FB_BASE ?= $(call conf,FB_BASE)
FB_WIDTH ?= $(call conf,FB_WIDTH)
FB_HEIGHT ?= $(call conf,FB_HEIGHT)
FB_STRIDE_BYTES ?= $(call conf,FB_STRIDE_BYTES)
LOAD_ADDR ?= 0x90000000
FB_BGR ?= $(if $(filter xbgr8888,$(call conf,FB_PIXEL_FORMAT)),1,0)
CC = clang
CFLAGS = --target=aarch64-none-elf -O2 -ffreestanding -fno-builtin -fno-pic -fno-stack-protector -mgeneral-regs-only \
         -fno-asynchronous-unwind-tables -std=c11 -Wall -Wextra -Werror \
         -DFB_BASE=$(FB_BASE)ull -DFB_WIDTH=$(FB_WIDTH)u -DFB_HEIGHT=$(FB_HEIGHT)u -DFB_STRIDE_BYTES=$(FB_STRIDE_BYTES)u -DFB_BGR=$(FB_BGR)
B = build
all: $(B)/payload.bin
$(B):
	mkdir -p $(B)
$(B)/start.o: src/start.S | $(B)
	$(CC) --target=aarch64-none-elf -c $< -o $@
$(B)/main.o: src/payload_main.c | $(B)
	$(CC) $(CFLAGS) -c $< -o $@
$(B)/render.o: ../stage0/src/render.c | $(B)
	$(CC) $(CFLAGS) -c $< -o $@
$(B)/payload.elf: $(B)/start.o $(B)/main.o $(B)/render.o linker.ld
	ld.lld -nostdlib -static -z norelro --defsym=LOAD_ADDR=$(LOAD_ADDR) -T linker.ld -o $@ $(B)/start.o $(B)/main.o $(B)/render.o
$(B)/payload.bin: $(B)/payload.elf
	llvm-objcopy -O binary $< $@
	@echo "payload.bin: $$(stat -c %s $@) bytes linked at $(LOAD_ADDR)"
clean:
	rm -rf $(B)
.PHONY: all clean
