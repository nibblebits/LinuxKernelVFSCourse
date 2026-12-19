/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Copyright (C) 2026 Daniel McCarthy */
/* Module 1 course: https://dragonzap.com/course/linux-kernel-development-build-a-virtual-filesystem-module-1?tracking=github */

#ifndef PEACHVFS_KERNEL_DISK_PTR_H
#define PEACHVFS_KERNEL_DISK_PTR_H
#include "pvfsinternals.h"
#include "kpeachvfs.h"
#include <linux/slab.h>

struct peachvfs_address;
struct peachvfs_instance;

#define PEACHVFS_DISK_PTR_SIGNATURE 0xfff4fff4

#define PEACHVFS_DISK_PTR


struct peachvfs_disk_ptr
{
    // TO HERE 
    uint64_t sig;
    void* ptr;
    uint64_t offset;
    ssize_t size;

    // return the address of here
    // REAL DATA WE ARE ALLOCATING
};

// disk ptr load 0x500, 0x600, size = 0x100

void* peachvfs_disk_ptr_new(struct peachvfs_instance* instance, uint64_t offset, ssize_t size);
int peachvfs_disk_ptr_load(struct peachvfs_instance* instance, void* disk_ptr_ptr);


// WONT BE IMPLEMENTED UNTIL WE HAVE BUCKETS 
void* peachvfs_disk_ptr_new_from_addr(struct peachvfs_instance* instance,
                     struct peachvfs_address* addr, ssize_t size);

void* peachvfs_disk_ptr_new_from_addr_load(struct peachvfs_instance* instance, 
                                            struct peachvfs_address* addr,
                                            ssize_t size);
                                            
void *peachvfs_disk_ptr_new_load(struct peachvfs_instance *instance,
                                 uint64_t offset, ssize_t size);

void peachvfs_disk_ptr_destroy(void* disk_ptr_ptr);
int peachvfs_disk_ptr_flush(struct peachvfs_instance* instance, void* disk_ptr_ptr);

int peachvfs_disk_ptr_flush_destroy(struct peachvfs_instance* instance, void* disk_ptr_ptr);
bool peachvfs_disk_ptr_valid(struct peachvfs_disk_ptr* disk_ptr);

void* peachvfs_disk_ptr_clone(struct peachvfs_instance* instance, void* disk_ptr_ptr);
ssize_t peachvfs_disk_ptr_elem_size(void* data_ptr);

struct peachvfs_disk_ptr* peachvfs_disk_ptr_get(void* data_ptr);
uint64_t peachvfs_disk_ptr_offset(void* data_ptr);

#endif