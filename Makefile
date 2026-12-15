QCC    ?= qcc
ARCH   ?= -Vgcc_ntox86_64
CFLAGS += -Wall -O2 -Iinclude
LDLIBS += -lm
BUILD  := build

TARGETS := $(BUILD)/pump_resmgr $(BUILD)/controller $(BUILD)/watchdog $(BUILD)/cpu_hog

all: $(TARGETS)

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%: src/%.c include/pump_common.h | $(BUILD)
	$(QCC) $(ARCH) $(CFLAGS) -o $@ $< $(LDLIBS)

clean:
	rm -rf $(BUILD)

.PHONY: all clean
