obj-m += xiaomi-mifs-wmi.o

KVER ?= $(shell uname -r)
KDIR ?= /lib/modules/$(KVER)/build
PWD  := $(shell pwd)

all:
	$(MAKE) -C $(KDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KDIR) M=$(PWD) clean

load: all
	sudo rmmod xiaomi_mifs_wmi || true
	sudo modprobe -r bitland_mifs_wmi redmi_wmi || true
	sudo modprobe sparse-keymap wmi
	sudo insmod ./xiaomi-mifs-wmi.ko

unload:
	sudo rmmod xiaomi_mifs_wmi || true
	sudo modprobe bitland_mifs_wmi redmi_wmi || true

.PHONY: all clean load unload
