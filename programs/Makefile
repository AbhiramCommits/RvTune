# `make`       assembles the programs with tools/miniasm.py (needs only Python).
# `make check` builds them again with GNU as and ld and requires identical code and symbols.

PYTHON   ?= python3
CROSS    ?= riscv64-unknown-elf-
MINIASM  := ../tools/miniasm.py
BUILD    := build
GNU      := build-gnu
PROGRAMS := sum_array matmul matmul_tuned fib branchy strided
ELFS     := $(PROGRAMS:%=$(BUILD)/%.elf)

.PHONY: all check clean
all: $(ELFS)

$(BUILD)/%.elf: %.s $(MINIASM)
	@mkdir -p $(BUILD)
	$(PYTHON) $(MINIASM) $< -o $@ --linemap $(BUILD)/$*.linemap.csv

$(GNU)/%.elf: %.s link.ld
	@mkdir -p $(GNU)
	$(CROSS)gcc -march=rv32im -mabi=ilp32 -nostdlib -Tlink.ld \
	  -Wl,--no-relax-gp -Wl,--no-warn-rwx-segments $< -o $@

check: $(ELFS) $(PROGRAMS:%=$(GNU)/%.elf)
	@for p in $(PROGRAMS); do \
	  for d in $(BUILD) $(GNU); do \
	    $(CROSS)objcopy -O binary $$d/$$p.elf $(GNU)/$$p.$$d.bin && \
	    $(CROSS)nm $$d/$$p.elf | grep -i ' [tbdr] ' | tr a-z A-Z | sort > $(GNU)/$$p.$$d.sym || exit 1; \
	  done; \
	  size=$$(wc -c < $(GNU)/$$p.$(GNU).bin); \
	  cmp -n $$size $(GNU)/$$p.$(BUILD).bin $(GNU)/$$p.$(GNU).bin && \
	  diff $(GNU)/$$p.$(BUILD).sym $(GNU)/$$p.$(GNU).sym && echo "$$p: identical to GNU" || exit 1; \
	done

clean:
	rm -rf $(BUILD) $(GNU)
