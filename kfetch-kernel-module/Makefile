obj-m += kfetch_mod.o

ARCH ?= riscv
CROSS_COMPILE ?= riscv64-linux-gnu-
KDIR ?= $(PWD)/../linux-v6.8-devkit

all:
	$(MAKE) -C $(KDIR) M=$(PWD) ARCH=$(ARCH) CROSS_COMPILE=$(CROSS_COMPILE) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean