# stage0 build: needs only clang + lld + llvm-objcopy (no aarch64 gcc).
#   make               -> build/stage0.bin
#   make test          -> host unit test of the renderer
#   make pic-check     -> proves the image is position independent
#   make FB_BASE=0xNNNNNNNN   override a device.conf value on the command line
CONF   ?= ../device/a50/device.conf
conf    = $(shell sed -n 's/^$(1)=\([^ \t\#]*\).*/\1/p' $(CONF) | head -n1)

FB_BASE          ?= $(call conf,FB_BASE)
FB_WIDTH         ?= $(call conf,FB_WIDTH)
FB_HEIGHT        ?= $(call conf,FB_HEIGHT)
FB_STRIDE_BYTES  ?= $(call conf,FB_STRIDE_BYTES)
CHAIN_LOAD_ADDR ?= $(call conf,CHAIN_LOAD_ADDR)
DIAG_DELAY_ITERS ?= $(call conf,DIAG_DELAY_ITERS)
FB_BGR           ?= $(if $(filter xbgr8888,$(call conf,FB_PIXEL_FORMAT)),1,0)

CC       = clang
LD       = ld.lld
OBJCOPY  = llvm-objcopy
OBJDUMP  = llvm-objdump

DECON_TRIGGER ?= 0
RESET_ACTION ?= 0
IMAGE_FLAGS ?= 0xa
IMAGE_TEXT_OFFSET ?= 0x80000
DEFS = -DDECON_TRIGGER=$(DECON_TRIGGER) -DRESET_ACTION=$(RESET_ACTION) -DIMAGE_FLAGS=$(IMAGE_FLAGS) -DIMAGE_TEXT_OFFSET=$(IMAGE_TEXT_OFFSET) -DFB_BASE=$(FB_BASE)ull -DFB_WIDTH=$(FB_WIDTH)u -DFB_HEIGHT=$(FB_HEIGHT)u \
       -DFB_STRIDE_BYTES=$(FB_STRIDE_BYTES)u -DFB_BGR=$(FB_BGR) \
       -DCHAIN_LOAD_ADDR=$(CHAIN_LOAD_ADDR)ull -DDIAG_DELAY_ITERS=$(DIAG_DELAY_ITERS)ull
CFLAGS = --target=aarch64-none-elf -O2 -ffreestanding -fno-builtin -fno-pic \
         -fno-stack-protector -mgeneral-regs-only -fno-asynchronous-unwind-tables \
         -std=c11 -Wall -Wextra -Werror $(DEFS)
SFLAGS = --target=aarch64-none-elf -c $(DEFS)
LDFLAGS = -nostdlib -static -z norelro -z noexecstack -T linker.ld

B = build
OBJS = $(B)/start.o $(B)/main.o $(B)/render.o $(B)/report.o

all: $(B)/stage0.bin

$(B):
	mkdir -p $(B)

$(B)/%.o: src/%.c src/render.h src/report.h src/sfr.h | $(B)
	$(CC) $(CFLAGS) -c $< -o $@

$(B)/%.o: src/%.S | $(B)
	$(CC) $(SFLAGS) $< -o $@

$(B)/stage0.elf: $(OBJS) linker.ld
	$(LD) $(LDFLAGS) -o $@ $(OBJS)

$(B)/stage0.bin: $(B)/stage0.elf
	$(OBJCOPY) -O binary $< $@
	@sz=$$(stat -c %s $@); echo "stage0.bin: $$sz bytes (FB_BASE=$(FB_BASE) CHAIN_LOAD_ADDR=$(CHAIN_LOAD_ADDR))"
	@if [ "$(FB_BASE)" = "0x0" ]; then echo "WARNING: FB_BASE=0 -> probe will NOT draw. Set it in device.conf (docs/GROUND_TRUTH.md)."; fi

test: $(B)/render_test $(B)/report_test $(B)/fdt_test $(B)/fbcon_test
	$(B)/fbcon_test
	$(B)/render_test
	$(B)/report_test
	@d=test/sample.dtb; [ -f $$d ] || { d=$(B)/sample_synth.dtb; python3 -I ../tests/gen_sample_dtb.py $$d; echo "fdt_test: test/sample.dtb absent, using synthetic fixture"; }; \
	$(B)/fdt_test $$d | tee $(B)/fdt_test.out | grep -q "ram=5 reserved=19" && echo "fdt_test: OK (5 RAM + 19 reserved entries)"

$(B)/fbcon_test: test/fbcon_test.c src/fbcon.c src/fbcon.h src/render.c src/render.h | $(B)
	gcc -std=c11 -Wall -Wextra -Werror -O1 -fsanitize=address,undefined -o $@ test/fbcon_test.c src/fbcon.c src/render.c

$(B)/fdt_part.h: src/main.c | $(B)
	awk '/^\/\* ---- FDT walk/{p=1} /^static void delay\(u64 n\);/{p=0} p' src/main.c > $@

$(B)/fdt_test: test/fdt_test.c $(B)/fdt_part.h src/render.c src/render.h
	gcc -std=c11 -Wall -Wextra -Wno-unused-function -O1 -fsanitize=address,undefined -o $@ test/fdt_test.c src/render.c

$(B)/report_test: test/report_test.c src/report.c src/report.h src/render.h | $(B)
	gcc -std=c11 -Wall -Wextra -Werror -O1 -fsanitize=address,undefined -o $@ test/report_test.c src/report.c

$(B)/render_test: test/render_test.c src/render.c src/render.h | $(B)
	gcc -std=c11 -Wall -Wextra -Werror -O1 -fsanitize=address,undefined -o $@ test/render_test.c src/render.c

# Relink at two different addresses; identical code bytes => no absolute addressing.
pic-check: $(OBJS) linker.ld
	@sed 's/\. = 0;/. = 0x40000000;/' linker.ld > $(B)/linker_hi.ld
	$(LD) -nostdlib -static -z norelro -T $(B)/linker_hi.ld -o $(B)/hi.elf $(OBJS)
	$(OBJCOPY) -O binary $(B)/hi.elf $(B)/hi.bin
	$(MAKE) -s $(B)/stage0.bin >/dev/null
	@cmp $(B)/hi.bin $(B)/stage0.bin && echo "pic-check: OK (identical at 0x0 and 0x40000000)" || \
	  { echo "pic-check: FAIL"; exit 1; }

clean:
	rm -rf $(B)

.PHONY: all test pic-check clean
