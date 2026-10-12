# programs/Makefile -- assemble the RV32IM test programs with miniasm.
#
# No external RISC-V toolchain is required: tools/miniasm.py is a self-contained
# assembler + ELF32 emitter.  The resulting ELF/linemap fixtures under build/
# are committed so the C++ test suite can run from a clean checkout.

PYTHON   ?= python3
MINIASM  := ../tools/miniasm.py
BUILD    := build
PROGRAMS := sum_array matmul matmul_tuned fib branchy strided
ELFS     := $(addprefix $(BUILD)/,$(addsuffix .elf,$(PROGRAMS)))

.PHONY: all clean list
all: $(ELFS)

$(BUILD)/%.elf: %.s $(MINIASM)
	@mkdir -p $(BUILD)
	$(PYTHON) $(MINIASM) $< -o $@ --linemap $(BUILD)/$*.linemap.csv

list:
	@echo $(ELFS)

clean:
	rm -rf $(BUILD)
