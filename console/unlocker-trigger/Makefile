# SPDX-License-Identifier: GPL-3.0-or-later
# SPDX-FileCopyrightText: Copyright 2026 quietsilicon
# Build the GTA VI unlocker trigger (ps5-payload-sdk):  make  ->  gtavi-unlocker-trigger.elf
# Host tests (no SDK):  make host-test
ifeq ($(PS5_PAYLOAD_SDK),)
    ifeq ($(filter host-test clean,$(MAKECMDGOALS)),)
        $(error PS5_PAYLOAD_SDK is undefined)
    endif
else
    include $(PS5_PAYLOAD_SDK)/toolchain/prospero.mk
endif

ELF := gtavi-unlocker-trigger.elf
CFLAGS := -Wall -Wextra -Werror -Os

all: $(ELF)

$(ELF): gtavi-unlocker-trigger.c trigger_core.c trigger_core.h
	$(CC) $(CFLAGS) -o $(ELF) gtavi-unlocker-trigger.c trigger_core.c -lSceRegMgr

host-test: host_test.c trigger_core.c trigger_core.h
	cc -std=c99 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined -o host_test host_test.c trigger_core.c
	./host_test

clean:
	rm -f $(ELF) host_test

.PHONY: all host-test clean
