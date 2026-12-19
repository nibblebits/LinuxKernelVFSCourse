/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Copyright (C) 2026 Daniel McCarthy */
/* Module 1 course: https://dragonzap.com/course/linux-kernel-development-build-a-virtual-filesystem-module-1?tracking=github */

#ifndef PEACHVFS_KERNEL_H
#define PEACHVFS_KERNEL_H
#include <linux/init.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/fs_context.h>
#include <linux/mm.h>
#include <linux/miscdevice.h>
#include <linux/buffer_head.h>
#include <linux/blkdev.h>
#include <linux/printk.h>
#include <linux/fs/super_types.h>
#include <linux/log2.h>
#include <linux/slab.h>
#include <linux/mutex.h>

#include <linux/list.h>
#include <linux/bug.h>

#include <linux/types.h>
//......
#include "pvfsinternals.h"

#define PEACHVFS_MAX_IO_BYTE_COUNT(hdr) (1024UL * 1024UL)

struct peachvfs_instance
{
    int flags;
    struct peachvfs_header hdr;

   // struct peachvfs_bucket_mem_instance* buckets[PEACHVFS_MAX_BUCKETS];

   struct super_block* sb;
  // struct peachvfs_journal* journal;

   struct mutex mutex;
};

enum
{
    PEACHVFS_DISK_ACTION_READ,
    PEACHVFS_DISK_ACTION_WRITE
};


int peachvfs_write(struct peachvfs_instance* instance, unsigned long offset, 
                unsigned long amount,
                 void* buf_in);
int peachvfs_write_raw(struct super_block* sb, unsigned long offset, unsigned long amount, void* buf_in);
             
int peachvfs_read(struct peachvfs_instance* instance, unsigned long offset, unsigned long amount, void* buf_out);
int peachvfs_read_raw(struct super_block* sb, unsigned long offset, unsigned long amount, void* buf_out);
int peachvfs_hdr_refresh(struct peachvfs_instance* instance);
struct peachvfs_header* peachvfs_hdr(struct peachvfs_instance* instance);
bool peachvfs_address_valid(struct peachvfs_address* address);
int peachvfs_disk_action(struct super_block* sb, unsigned long offset, 
                        unsigned long amount, void* buf, int type);
#endif