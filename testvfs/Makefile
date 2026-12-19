# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Daniel McCarthy
# Module 1 course: https://dragonzap.com/course/linux-kernel-development-build-a-virtual-filesystem-module-1?tracking=github

obj-m += testvfs.o

all:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) modules

clean:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) clean 