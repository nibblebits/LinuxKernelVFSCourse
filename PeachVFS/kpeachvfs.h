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

#endif