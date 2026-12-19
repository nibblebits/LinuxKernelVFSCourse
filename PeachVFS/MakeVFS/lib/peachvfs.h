/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Copyright (C) 2026 Daniel McCarthy */
/* Module 1 course: https://dragonzap.com/course/linux-kernel-development-build-a-virtual-filesystem-module-1?tracking=github */

#ifndef PEACHVFS_H
#define PEACHVFS_H

#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <sys/types.h>

#define PEACHVFS_SIGNATURE 0xfff4ff22ff13ffaa
#define PEACHVFS_VERSION_NUMBER 100
#define PEACHVFS_MAX_FILENAME 108

#define PEACHVFS_CLUSTER_SIZE 4096
#define PEACHVFS_MAX_BUCKETS 64
#define PEACHVFS_DEFAULT_FILE_SLOTS_PER_TABLE 10

struct peachvfs_instance;
struct peachvfs_file;


enum
{
    PEACHVFS_FILE_ITERATOR_DATA_MODE_READ,
    PEACHVFS_FILE_ITERATOR_DATA_MODE_WRITE
};

struct peachvfs_file_binary_data_block;
typedef int (*PEACHVFS_FILE_ITERATOR_DATA_FUNCTION)(struct peachvfs_instance* instance, 
                                                    struct peachvfs_file* file,
                                                    struct peachvfs_file_binary_data_block* block,
                                                    uint64_t amount_can_access_from_offset,
                                                    int64_t offset_in_block_data,
                                                    void* buf);


struct peachvfs_disk_journal_entry
{
    // should match the peachvfs signature
    uint64_t sig;
    uint64_t checksum;
    uint64_t t_bytes;
    uint64_t s_byte;
    uint64_t e_byte;

    char bytes[];
} __attribute__((packed));


struct peachvfs_disk_journal
{
    uint64_t sig;
    uint64_t checksum;
    uint64_t t_entries;

    struct peachvfs_disk_journal_entry entries[];
} __attribute__((packed));

enum
{
    PEACHVFS_BUCKET_TYPE_FILE_METADATA,
    PEACHVFS_BUCKET_TYPE_BINARY_DATA,
    PEACHVFS_BUCKET_TYPE_JOURNAL
};

enum
{
    PEACHVFS_FILE_NULL,
    PEACHVFS_FILE_FILE,
    PEACHVFS_FILE_DIRECTORY,
    PEACHVFS_FILE_NEXT_CLUSTER_POINTER,
    PEACHVFS_FILE_DIRECTORY_END,
    PEACHVFS_FILE_METADATA_START_POINT
};

enum
{
    PEACHVFS_ITERATOR_SEEK_START,
    PEACHVFS_ITERATOR_SEEK_END
};

enum
{
    PEACHVFS_FILE_READ = 0b00000001,
    PEACHVFS_FILE_WRITE = 0b00000010
};

enum
{
    PEACHVFS_ADDRESS_INIT_AFTER_CLUSTER_TABLE_FLAG = 0b00000001
};

enum
{
    PEACHVFS_CLUSTER_SEARCH_FLAG_MARK_FOUND_TAKEN = 0b00000001
};

enum
{
    PEACHVFS_STATE_NULL,
    PEACHVFS_STATE_START_POINT_FOUND
};


struct peachvfs_instance
{
    // mmap
    void* map;

    // open file pointer
    int fd; 

    // maximum size of the file
    size_t max_size;

    // auto increment inode number
    uint64_t inode_no;
};

struct peachvfs_bucket_table_entry
{
    uint64_t b_offset;
    uint64_t e_offset;
    int32_t type;
} __attribute__((packed));


struct peachvfs_address
{
    int64_t bucket_index;
    int64_t cluster_index;
    int64_t offset;
} __attribute__((packed));

struct peachvfs_address_and_size
{
    struct peachvfs_address addr;
    uint64_t size;
} __attribute__((packed));

struct peachvfs_header
{
    uint64_t sig;
    uint16_t version;
    uint64_t t_buckets;
    uint64_t t_blocks;
    uint64_t ta_blocks;
    uint32_t c_size;
    uint32_t file_slots_per_table;

    struct peachvfs_address root_dir_addr;

    struct peachvfs_address_and_size journal_addr;
    struct peachvfs_bucket_table_entry b_entries[PEACHVFS_MAX_BUCKETS];
} __attribute__((packed));

enum
{
    PEACHVFS_BUCKET_CLUSTER_FREE = 0b00000001,
    PEACHVFS_BUCKET_CLUSTER_CORRUPTED = 0b00000010,
    PEACHVFS_BUCKET_CLUSTER_RESERVED = 0b00000100
};

// becomes an array of this structure type, where each byte
// represents a cluster on th disk 
struct peachvfs_bucket_cluster_desc
{
    uint8_t flags;
} __attribute__((packed));

struct peachvfs_bucket
{
    uint8_t type;
    int16_t index;

    struct
    {
        off_t begin;
        off_t end;
    } range;

    uint64_t t_clusters;
    uint8_t data[];
} __attribute__((packed));

struct peachvfs_file
{
    int32_t type;
    uint64_t inode_no;
    uint8_t name[PEACHVFS_MAX_FILENAME];
    int32_t permissions;
    int64_t f_size;

    struct 
    {
       uint64_t atime;
       uint64_t ctime;
       uint64_t mtime;
    } timestamps;

    struct
    {
        struct peachvfs_address addr;
        struct peachvfs_address metadata_addr;
    } data;
    
    uint64_t max_data_desc_count;
} __attribute__((packed));

struct peachvfs_file_metadata_start
{
    struct
    {
        uint8_t type;
        uint16_t t_files;
        uint16_t t_slots;
        struct peachvfs_address last_entry_addr;
    } metadata;
} __attribute__((packed));

enum 
{
    PEACHVFS_FILE_BINARY_DATA_BLOCK_TYPE_EMPTY,
    PEACHVFS_FILE_BINARY_DATA_BLOCK_TYPE_END,
    PEACHVFS_FILE_BINARY_DATA_PHYSICAL_ENTRY,
    PEACHVFS_FILE_BINARY_DATA_BLOCK_TYPE_BLOCK_STRUCTURE_PTR
};

struct peachvfs_file_binary_data_block
{
    int type;
    struct
    {
        // 0, 20 
        uint64_t sl_cluster;
        uint64_t el_cluster;
    } block_desc;

    // 28 - 38
    struct peachvfs_address addr;
} __attribute__((packed));

struct peachvfs_file_iter
{

    struct peachvfs_address addr;
};

struct peachvfs_bucket_iter
{
    int32_t type;
    struct peachvfs_bucket* bucket;
    int32_t index;
};

struct peachvfs_bucket_cluster_iter
{
    struct peachvfs_bucket* bucket;
    struct peachvfs_address addr;
};

int peachvfs_create(const char* filename, size_t medium_size);
struct peachvfs_bucket* peachvfs_bucket_from_ptr(struct peachvfs_instance* instance, void* ptr);
struct peachvfs_bucket* peachvfs_bucket_ptr(struct peachvfs_instance* instance, off_t bucket_index);
struct peachvfs_bucket_cluster_desc* peachvfs_bucket_cluster_desc_get(struct peachvfs_bucket* bucket,
                                                                     size_t index);

int peachvfs_address_from_ptr(struct peachvfs_instance* instance, void* ptr, struct peachvfs_address* address_out);

int peachvfs_fs_bucket_iter_find_next(struct peachvfs_instance* instance, 
                                struct peachvfs_bucket_iter* bucket_iter_out);
void* peachvfs_bucket_cluster_ptr(struct peachvfs_instance* instance, struct peachvfs_bucket* bucket, off_t cluster_index);

#endif