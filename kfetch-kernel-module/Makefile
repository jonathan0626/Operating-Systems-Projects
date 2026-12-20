ifneq ($(KERNELRELEASE),)
obj-m := kfetch_mod.o
else
KDIR ?= /lib/modules/$(shell uname -r)/build
CFLAGS ?= -O2
USER_FLAGS := -std=c11 -Wall -Wextra -Wpedantic
GUEST_CC ?= $(if $(CROSS_COMPILE),$(CROSS_COMPILE),riscv64-linux-gnu-)gcc

.PHONY: all module client test guest clean
all: module client

# ARCH and CROSS_COMPILE are inherited from the caller by the kernel build.
# Linux 6.1 on RISC-V cannot relocate the .eh_frame entries emitted by some
# newer toolchains. Apply these flags to both the driver and generated .mod.c.
ifeq ($(ARCH),riscv)
MODULE_FLAGS := -fno-asynchronous-unwind-tables -fno-unwind-tables
endif
module:
	$(MAKE) -C "$(KDIR)" M="$(CURDIR)" KCFLAGS="$(KCFLAGS) $(MODULE_FLAGS)" modules

client: kfetch_cli

kfetch_cli: kfetch_cli.c kfetch.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(USER_FLAGS) $< $(LDFLAGS) -o $@

kfetch_test_host: kfetch_test.c kfetch.h kfetch_report.h
	$(CC) $(CPPFLAGS) $(CFLAGS) $(USER_FLAGS) $< $(LDFLAGS) -o $@

test: kfetch_test_host kfetch_cli
	./kfetch_test_host --offline
	./kfetch_cli --help >/dev/null
	@for mask in -1 64 4294967296 9foo 0xg ''; do \
		status=0; ./kfetch_cli "$$mask" 2>/dev/null || status=$$?; \
		test $$status -eq 2 || exit 1; \
	done

guest: kfetch_test kfetch_cli.riscv

kfetch_test: kfetch_test.c kfetch.h kfetch_report.h
	$(GUEST_CC) $(CPPFLAGS) $(CFLAGS) $(USER_FLAGS) -static $< $(LDFLAGS) -o $@

kfetch_cli.riscv: kfetch_cli.c kfetch.h
	$(GUEST_CC) $(CPPFLAGS) $(CFLAGS) $(USER_FLAGS) -static $< $(LDFLAGS) -o $@

clean:
	$(RM) kfetch_cli kfetch_test_host kfetch_test kfetch_cli.riscv
	$(RM) kfetch_mod.o kfetch_mod.ko kfetch_mod.mod kfetch_mod.mod.c kfetch_mod.mod.o
	$(RM) modules.order Module.symvers .modules.order.cmd .Module.symvers.cmd
	$(RM) .kfetch_mod.o.cmd .kfetch_mod.mod.cmd .kfetch_mod.mod.o.cmd .kfetch_mod.ko.cmd
endif
