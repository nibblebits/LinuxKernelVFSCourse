# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Daniel McCarthy
# Module 1 course: https://dragonzap.com/course/linux-kernel-development-build-a-virtual-filesystem-module-1?tracking=github

all:
	gcc ./lib/peachvfs.c -o ./build/lib/peachvfs.o -c -g
	gcc -g main.c ./build/lib/peachvfs.o -o ./makevfs

clean:
	rm ./build/lib/peachvfs.o
	rm ./makevfs