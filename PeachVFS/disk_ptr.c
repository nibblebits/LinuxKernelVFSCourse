// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Daniel McCarthy
// Module 1 course: https://dragonzap.com/course/linux-kernel-development-build-a-virtual-filesystem-module-1?tracking=github

#include "kpeachvfs.h"
#include "disk_ptr.h"
#include <linux/slab.h>
#include <linux/memory.h>

bool peachvfs_disk_ptr_valid(struct peachvfs_disk_ptr *disk_ptr)
{
    return disk_ptr && disk_ptr->sig == PEACHVFS_DISK_PTR_SIGNATURE;
}

uint64_t peachvfs_disk_ptr_offset(void *data_ptr)
{
    struct peachvfs_disk_ptr *disk_ptr = peachvfs_disk_ptr_get(data_ptr);
    if (!disk_ptr)
    {
        printk("%s BUG you cannot pass non disk pointers here\n", __FUNCTION__);
        return 0;
    }

    return disk_ptr->offset;
}

ssize_t peachvfs_disk_ptr_elem_size(void *data_ptr)
{
    struct peachvfs_disk_ptr *disk_ptr = peachvfs_disk_ptr_get(data_ptr);
    if (!disk_ptr)
    {
        printk("%s bug you are passing an invalid ptr here\n", __FUNCTION__);
        return 0;
    }

    return disk_ptr->size;
}

struct peachvfs_disk_ptr *peachvfs_disk_ptr_get(void *data_ptr)
{
    if (!data_ptr)
    {
        return NULL;
    }

    struct peachvfs_disk_ptr *disk_ptr = data_ptr - sizeof(struct peachvfs_disk_ptr);
    if (!peachvfs_disk_ptr_valid(disk_ptr))
    {
        printk("%s warning you passed a non disk ptr to the disk ptr utility\n", __FUNCTION__);
        dump_stack();
        return NULL;
    }

    return disk_ptr;
}

void *peachvfs_disk_ptr_new(struct peachvfs_instance *instance,
                            uint64_t offset, ssize_t size)
{
    int res = 0;
    struct peachvfs_disk_ptr *disk_ptr = NULL;
    void *ptr = NULL;
    void *data = NULL;
    if (size <= 0 || size > SIZE_MAX - sizeof(*disk_ptr))
    {
        res = -EINVAL;
        goto out;
    }

    data = kvzalloc(sizeof(*disk_ptr) + size, GFP_KERNEL);
    if (!data)
    {
        res = -ENOMEM;
        goto out;
    }

    ptr = data + sizeof(*disk_ptr);
    disk_ptr = (struct peachvfs_disk_ptr *)data;
    disk_ptr->sig = PEACHVFS_DISK_PTR_SIGNATURE;
    disk_ptr->ptr = ptr;
    disk_ptr->offset = offset;
    disk_ptr->size = size;

out:
    if (res < 0)
    {
        if (data)
        {
            kvfree(data);
            disk_ptr = NULL;
            data = NULL;
            ptr = NULL;
        }
    }

    return ptr;
}

int peachvfs_disk_ptr_load(struct peachvfs_instance *instance, void *disk_ptr_ptr)
{
    int res = 0;
    struct peachvfs_disk_ptr *disk_ptr = peachvfs_disk_ptr_get(disk_ptr_ptr);
    if (!disk_ptr)
    {
        res = -EINVAL;
        goto out;
    }

    res = peachvfs_read(instance, disk_ptr->offset, disk_ptr->size, disk_ptr->ptr);
out:
    return res;
}

void *peachvfs_disk_ptr_new_load(struct peachvfs_instance *instance,
                                 uint64_t offset, ssize_t size)
{
    int res = 0;
    void *disk_ptr_ptr = peachvfs_disk_ptr_new(instance, offset, size);
    if (!disk_ptr_ptr)
    {
        res = -ENOMEM;
        goto out;
    }

    res = peachvfs_disk_ptr_load(instance, disk_ptr_ptr);
    if (res < 0)
    {
        goto out;
    }

out:
    if (res < 0)
    {
        peachvfs_disk_ptr_destroy(disk_ptr_ptr);
        disk_ptr_ptr = NULL;
    }

    return disk_ptr_ptr;
}

// new from addr TODO when buckets are done
// new from addr load TODO when buckets are done

void *peachvfs_disk_ptr_clone(struct peachvfs_instance *instance, void *disk_ptr_ptr)
{
    void *data_clone = NULL;
    struct peachvfs_disk_ptr *disk_ptr = peachvfs_disk_ptr_get(disk_ptr_ptr);
    if (!disk_ptr)
    {
        printk("%s BUG: you may only provide a disk pointer here\n", __FUNCTION__);
        return NULL;
    }

    data_clone = peachvfs_disk_ptr_new(instance,
                                       disk_ptr->offset,
                                       disk_ptr->size);
    if (!data_clone)
    {
        return NULL;
    }

    memcpy(data_clone, disk_ptr_ptr, disk_ptr->size);
    return data_clone;
}

void peachvfs_disk_ptr_destroy(void *disk_ptr_ptr)
{
    if (!disk_ptr_ptr)
    {
        return;
    }

    struct peachvfs_disk_ptr *disk_ptr = peachvfs_disk_ptr_get(disk_ptr_ptr);
    if (!disk_ptr)
    {
        printk("%s warning you tried to destroy a non disk pointer\n", __FUNCTION__);
        return;
    }

    kvfree(disk_ptr);
}

int peachvfs_disk_ptr_flush(struct peachvfs_instance *instance, void *disk_ptr_ptr)
{
    int res = 0;
    struct peachvfs_disk_ptr *disk_ptr = peachvfs_disk_ptr_get(disk_ptr_ptr);
    if (!disk_ptr)
    {
        printk("%s your trying to flush a non disk pointer\n", __FUNCTION__);
        res = -EIO;
        goto out;
    }

    res = peachvfs_write(instance, disk_ptr->offset, disk_ptr->size, disk_ptr->ptr);
    if (res < 0)
    {
        goto out;
    }

out:
    return res;
}

int peachvfs_disk_ptr_flush_destroy(struct peachvfs_instance* instance, void* disk_ptr_ptr)
{
    int res = peachvfs_disk_ptr_flush(instance, disk_ptr_ptr);

    peachvfs_disk_ptr_destroy(disk_ptr_ptr);
    return res;
}