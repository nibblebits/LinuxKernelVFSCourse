// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Daniel McCarthy
// Module 1 course: https://dragonzap.com/course/linux-kernel-development-build-a-virtual-filesystem-module-1?tracking=github

#include <linux/string.h>
#include <linux/errno.h>
#include <linux/stddef.h>

#include <linux/string.h>
#include <linux/fs.h>
#include <linux/statfs.h>

#include "kpeachvfs.h"
#include "disk_ptr.h"

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Daniel McCarthy");
MODULE_DESCRIPTION("PeachVFS Kernel Module Original Author Daniel McCarthy");
MODULE_VERSION("1.0");

bool peachvfs_address_valid(struct peachvfs_address* address)
{
    return address->bucket_index != -1;
}

static struct peachvfs_instance* peachvfs_instance_new(struct super_block* sb)
{
    int res =0;

    struct peachvfs_instance* instance = kzalloc(sizeof(*instance), GFP_KERNEL);
    if (!instance)
    {
        res = -ENOMEM;
        goto out;
    }

    instance->sb = sb;
    // setup the journal later..


out:
    if (res < 0)
    {
        kfree(instance);
        instance = NULL;
    }
    return instance;
}

int peachvfs_disk_action(struct super_block* sb, unsigned long offset, 
                        unsigned long amount, void* buf, int type)
{
    int res = 0;
    u64 device_size;

    if ((!buf && amount) || !sb->s_blocksize)
    {
        return -EINVAL;
    }
    
    device_size = bdev_nr_bytes(sb->s_bdev);
    if (offset > device_size || amount > device_size - offset)
    {
        return -EIO;
    }

    unsigned long block_no = offset / sb->s_blocksize;
    unsigned long bytes_dealt_with = 0;
    void* c_ptr = buf;
    unsigned long c_offset = offset;
    while(bytes_dealt_with < amount)
    {
        unsigned long block_offset = c_offset % sb->s_blocksize;
        unsigned long amount_to_handle = sb->s_blocksize - block_offset;
        if (bytes_dealt_with + amount_to_handle > amount)
        {
            amount_to_handle = amount - bytes_dealt_with;
        }
        struct buffer_head* buf_h = sb_bread(sb, block_no);
        if (!buf_h)
        {
            res = -EIO;
            goto out;
        }

        if (type == PEACHVFS_DISK_ACTION_READ)
        {
            memcpy(c_ptr, buf_h->b_data + block_offset, amount_to_handle);
            mark_buffer_dirty(buf_h);
        }
        else if(type == PEACHVFS_DISK_ACTION_WRITE)
        {
            memcpy(buf_h->b_data + block_offset, c_ptr, amount_to_handle);
            mark_buffer_dirty(buf_h);
        }
        bytes_dealt_with += amount_to_handle;
        c_ptr += amount_to_handle;
        c_offset += amount_to_handle;
        brelse(buf_h);
        block_no++;
    }

out:
    return res;
}


int peachvfs_write_raw(struct super_block* sb, unsigned long offset, unsigned long amount, void* buf_in)
{
    return peachvfs_disk_action(sb, offset, amount, buf_in, PEACHVFS_DISK_ACTION_WRITE);
}

int peachvfs_write(struct peachvfs_instance* instance, unsigned long offset, 
                unsigned long amount,
                 void* buf_in)
{
    struct super_block* sb = instance->sb;
    return peachvfs_disk_action(sb, offset, amount, buf_in, PEACHVFS_DISK_ACTION_WRITE);
}

int peachvfs_read_raw(struct super_block* sb, unsigned long offset, unsigned long amount, void* buf_out)
{
    return peachvfs_disk_action(sb, offset, amount, buf_out, PEACHVFS_DISK_ACTION_READ);
}

int peachvfs_read(struct peachvfs_instance* instance, unsigned long offset, unsigned long amount, void* buf_out)
{
    struct super_block* sb = instance->sb;
    return peachvfs_read_raw(sb, offset, amount, buf_out);
}

int peachvfs_hdr_refresh(struct peachvfs_instance* instance)
{
    int res = 0;
    struct super_block* sb = instance->sb;
    res = peachvfs_read_raw(sb, 0, sizeof(struct peachvfs_header), &instance->hdr);
    if (res < 0)
    {
        printk("%s failed to read peachvfs header\n", __FUNCTION__);
        goto out;
    }

out:
    return res;
}

struct peachvfs_header* peachvfs_hdr(struct peachvfs_instance* instance)
{
    return &instance->hdr;
}

static int peachvfs_hdr_validate(struct super_block *sb, struct peachvfs_header* hdr)
{
    u64 device_size = bdev_nr_bytes(sb->s_bdev);
    if (hdr->sig != PEACHVFS_SIGNATURE ||
        hdr->version > PEACHVFS_VERSION_NUMBER ||
        hdr->t_buckets == 0 || hdr->t_buckets > PEACHVFS_MAX_BUCKETS ||
        hdr->c_size == 0 || !is_power_of_2(hdr->c_size) || 
        hdr->file_slots_per_table < 2 || 
        hdr->file_slots_per_table > U16_MAX ||
        !peachvfs_address_valid(&hdr->root_dir_addr))
    {
        return -EINVAL;
    }

    // TOdo later check the buckets

    return 0;
}

void peachvfs_fs_superblock_inode_destory(struct inode* inode)
{
    struct peachvfs_file_instance* f_inst = inode->i_private;
    if (f_inst)
    {
        printk("%s destroying the inode for %s\n", __FUNCTION__, f_inst->file->name);
       // peachvfs_file_instance_free(f_inst);
        inode->i_private = NULL;
    }


    free_inode_nonrcu(inode);
}

static void peachvfs_fs_superblock_put(struct super_block* sb)
{
    struct peachvfs_instance* instance = sb->s_fs_info;
    if (!instance)
    {
        return;
    }

    // Free the journal


    // free the buckets

    // free the instance
    kfree(instance);
    sb->s_fs_info = NULL;

}

static int peachvfs_fs_superblock_statfs(struct dentry* dentry, struct kstatfs* kstatfs)
{
    struct super_block* sb = dentry->d_sb;
    struct peachvfs_instance* inst = sb->s_fs_info;
    struct peachvfs_header* hdr = peachvfs_hdr(inst);

    mutex_lock(&inst->mutex);
    kstatfs->f_type = (long) hdr->sig;
    kstatfs->f_bsize = hdr->c_size;

    kstatfs->f_bfree = hdr->ta_blocks;
    kstatfs->f_bavail = hdr->ta_blocks;
    kstatfs->f_blocks = hdr->t_blocks;
    kstatfs->f_bfree = hdr->ta_blocks;
    kstatfs->f_bavail = hdr->ta_blocks;

    return 0;
}

int peachvfs_fs_superblock_inode_write(struct inode* inode, struct writeback_control* wbc)
{
    int res = 0;
    struct super_block* sb = inode->i_sb;
    struct peachvfs_instance* instance = sb->s_fs_info;
    struct peachvfs_file_instance* f_inst = inode->i_private;
    if (!f_inst)
    {
        return 0;
    }

    // For optimization later, dont flush directly to the disk the inode
    // use this function and maintain accurate reference counting, and dirtyness.

    return res;
}
static struct super_operations peachvfs_fs_superblock_ops = {
        .write_inode = peachvfs_fs_superblock_inode_write,
        .put_super = peachvfs_fs_superblock_put,
        .destroy_inode = peachvfs_fs_superblock_inode_destory,
        .statfs = peachvfs_fs_superblock_statfs
};
static int peachvfs_fill_super(struct super_block* sb, struct fs_context* context)
{
    int res = 0;
    struct peachvfs_instance* instance = NULL;
    struct peachvfs_header* hdr = NULL;
    struct peachvfs_file_instance* root_dir_file_inst = NULL;
    struct inode* root_inode = NULL;
    unsigned long cluster_size = 0;

    sb->s_blocksize = PAGE_SIZE;
    sb->s_blocksize_bits = PAGE_SHIFT;
    sb->s_magic = PEACHVFS_SIGNATURE;
    sb->s_op = &peachvfs_fs_superblock_ops;

    sb->s_time_gran = 1;
    instance = peachvfs_instance_new(sb);
    if (!instance)
    {
        printk("%s failed to allocate instance\n", __FUNCTION__);
        res = -ENOMEM;
        goto out;
    }

    mutex_init(&instance->mutex);
    sb->s_fs_info = instance;

    res = peachvfs_hdr_refresh(instance);
    if (res < 0)
    {
        goto out;
    }

    hdr = peachvfs_hdr(instance);
    if (!hdr)
    {
        res = -EIO;
        goto out;
    }

    res = peachvfs_hdr_validate(sb, hdr);
    if (res < 0)
    {
        printk("%s invalid filesystem header\n", __FUNCTION__);
        goto out;
    }

    cluster_size = hdr->c_size;
    res = sb_set_blocksize(sb, cluster_size);
    if (res <= 0)
    {
        printk("%s failed to set blocksize to our cluster size reformat with a valid cluster size\n", __FUNCTION__);
        res = -EINVAL;
        goto out;
    }

    struct peachvfs_header* hdr2 = peachvfs_disk_ptr_new(instance, 0, sizeof(*hdr2));
    peachvfs_disk_ptr_load(instance, hdr2);
    printk("%s Version No: %i\n", __FUNCTION__, (int) hdr2->version);

    peachvfs_disk_ptr_destroy(hdr2);
    res = -EIO;


    // load the buckts

    // create a new root indoe

out:
    return res;
}
static int peachvfs_fs_cops_get_tree(struct fs_context* fc)
{
    return get_tree_bdev(fc, peachvfs_fill_super);
}

static void peachvfs_cops_free(struct fs_context* context)
{

}

struct fs_context_operations peachvfs_context_ops = {
    .get_tree = peachvfs_fs_cops_get_tree,
    .free = peachvfs_cops_free,
    .parse_param = NULL,
    .reconfigure  = NULL,
};

static int peachvfs_fs_context_init(struct fs_context* context)
{
    context->ops = &peachvfs_context_ops;
    return 0;
}

static struct file_system_type peachvfs_fs_type = {
    .owner = THIS_MODULE,
    .name="peachvfs",
    .kill_sb=kill_block_super,
    .init_fs_context = peachvfs_fs_context_init
};

static int __init peachvfs_init(void)
{
    printk(KERN_INFO "peachvfs: registering filesystem\n");
    return register_filesystem(&peachvfs_fs_type);
}
static void __exit peachvfs_exit(void)
{
    printk(KERN_INFO "PEACHVFS: Exiting,  module unloaded\n");
    unregister_filesystem(&peachvfs_fs_type);
}
module_init(peachvfs_init);
module_exit(peachvfs_exit);