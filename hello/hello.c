// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Daniel McCarthy
// Module 1 course: https://dragonzap.com/course/linux-kernel-development-build-a-virtual-filesystem-module-1?tracking=github

#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Daniel McCarthy");
MODULE_DESCRIPTION("A simple hello world linux kernel module");
MODULE_VERSION("1.0");

static int __init hello_init(void)
{
    printk(KERN_INFO "helloworld: Hey my first module!\n");
    return 0;
}


static void __exit hello_exit(void)
{
    printk(KERN_INFO "helloworld: Goodbye module unloaded\n");
}

module_init(hello_init);
module_exit(hello_exit);