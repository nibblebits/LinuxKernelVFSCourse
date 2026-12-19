# Linux Kernel Development: Build a Virtual Filesystem

[Take Module 1 on DragonZap](https://dragonzap.com/course/linux-kernel-development-build-a-virtual-filesystem-module-1?tracking=github) · Taught by Daniel McCarthy

**Module 2 will be released in April 2027.**

In Module 1, you'll build a Linux kernel module, mount a small in-memory filesystem, and start writing PeachVFS, a filesystem that stores data on disk. Along the way, you'll see how the Linux Virtual Filesystem (VFS) connects commands like `ls` and `cat` to the C functions you write.

## What's in this repository

| Project | What you'll build |
| --- | --- |
| [hello](hello/) | A kernel module that writes to the kernel log when you load and unload it. |
| [testvfs](testvfs/) | An in-memory filesystem with one file, `test.txt`. Its initial contents are `hello world`. |
| [MakeVFS](PeachVFS/MakeVFS/) | A user-space tool that creates a PeachVFS disk image and sets up the filesystem header, cluster tables, buckets, and root directory. |
| [PeachVFS](PeachVFS/) | The kernel driver that reads the image header, manages the superblock, and accesses data on disk. |

**Where Module 1 ends** — The PeachVFS driver reads the header and logs its version, then returns `-EIO` from [`peachvfs_fill_super()`](PeachVFS/peachvfs.c). A mount attempt will report an I/O error at this stage. Use `testvfs` for the working mount example.

## Getting started

Use a Linux virtual machine for the exercises. Install Git, GCC, Make, and the kernel headers that match the running kernel. Kernel APIs change between releases, so use the course environment if you encounter differences.

On Ubuntu, you can install the dependencies and clone the repository with these commands.

```sh
sudo apt update
sudo apt install git build-essential linux-headers-$(uname -r)
git clone https://github.com/nibblebits/LinuxKernelVFSCourse.git
cd LinuxKernelVFSCourse
```

### Try the first kernel module

Run these commands from the repository root.

```sh
cd hello
make
sudo insmod ./hello.ko
sudo rmmod hello
sudo dmesg | grep 'helloworld:' | tail -n 2
cd ..
```

Look for both messages in the kernel log.

```text
helloworld: Hey my first module!
helloworld: Goodbye module unloaded
```

### Build the filesystem projects

Run each build from its own directory. The parentheses return you to the repository root after each command.

```sh
(cd testvfs && make)
(cd PeachVFS/MakeVFS && mkdir -p build/lib && make)
(cd PeachVFS && make)
```

These builds produce `testvfs.ko`, `makevfs`, and `peachvfs_mod.ko`, respectively.

### Create a PeachVFS image

MakeVFS creates a 1 GiB image and **overwrites any existing file at the output path**. This example creates a fresh temporary directory for the image.

```sh
image_dir=$(mktemp -d) &&
    ./PeachVFS/MakeVFS/makevfs create "$image_dir/peachvfs.img" &&
    ls -lh "$image_dir/peachvfs.img"
```

## License

Copyright (C) 2026 Daniel McCarthy.

The source code in this repository is licensed under the [GNU General Public License](LICENSE), version 2 or any later version (`GPL-2.0-or-later`).
