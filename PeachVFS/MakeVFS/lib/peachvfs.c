#include "peachvfs.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <memory.h>
#include <errno.h>


int peachvfs_flush(struct peachvfs_instance* instance)
{
    int res = msync(instance->map, instance->max_size, MS_SYNC);
    return res;
}

void* peachvfs_offset_ptr(struct peachvfs_instance* instance, off_t offset)
{
    return (void*)(instance->map+offset);
}

struct peachvfs_header* peachvfs_hdr(struct peachvfs_instance* instance)
{
    return (struct peachvfs_header*) peachvfs_offset_ptr(instance, 0);
}

void peachvfs_address_invalidate(struct peachvfs_address* addr)
{
    addr->bucket_index = -1;
}

off_t peachvfs_fs_bucket_find_free_position(struct peachvfs_instance* instance, 
                                            size_t size, 
                                            struct peachvfs_bucket_table_entry** table_entry_out,
                                            uint64_t* index_out
                                        )
{
    int res = 0;
    off_t offset = 0;
    struct peachvfs_bucket_table_entry* entry  = NULL;
    struct peachvfs_header* hdr = peachvfs_hdr(instance);
    if (hdr->t_buckets == 0)
    {
        offset = sizeof(*hdr);
        entry = &hdr->b_entries[0];
        hdr->t_buckets++;
        goto out;
    }

    if (hdr->t_buckets >= PEACHVFS_MAX_BUCKETS)
    {
        offset = 0;
        res = -1;
        goto out;
    }

    uint64_t index = hdr->t_buckets;
    offset = hdr->b_entries[hdr->t_buckets -1].e_offset;
    entry = &hdr->b_entries[index];
    hdr->t_buckets++;
    if (index_out)
    {
        *index_out = index;
    }

out:
    if (table_entry_out)
    {
        if (res < 0)
        {
            offset = 0;
            entry = NULL;
        }
        *table_entry_out = entry;
    }

    return offset; 
}

int peachvfs_fs_bucket_overlap(struct peachvfs_instance* instance, size_t start_byte, size_t end_byte)
{
    struct peachvfs_header* hdr = peachvfs_hdr(instance);
    for(size_t i = 0; i < hdr->t_buckets; i++)
    {
        struct peachvfs_bucket_table_entry* entry = &hdr->b_entries[i];
        if (start_byte >= entry->b_offset && end_byte <= entry->e_offset)
        {
            return -1;
        }
    }
    return 0;
}

int peachvfs_fs_bucket_create(struct peachvfs_instance* instance, int type, size_t size, struct peachvfs_bucket** bucket_out)
{
    int res = 0;
    size_t start_byte = 0;
    sie_t end_byte = 0;
    struct peachvfs_bucket_table_entry* table_entry = NULL;
    size += sizeof(struct peachvfs_bucket);
    struct peachvfs_header* hdr = peachvfs_hdr(instance);
    
    uint64_t index = 0;
    off_t b_pos = peachvfs_fs_bucket_find_free_position(instance, size, &table_entry, &index);
    if (b_pos == 0 || !table_entry)
    {
        res = -1;
        goto out;
    }

    struct peachvfs_bucket* bucket = (struct peachvfs_bucket*) peachvfs_fs_pos_ptr(instance, b_pos);
    size_t t_clusters = size /  hdr->c_size;
    start_byte = b_pos;
    end_byte = b_pos + size;
    bucket->range.begin = start_byte;
    bucket->range.end = end_byte;
    bucket->type = type;
    bucket->t_clusters = t_clusters;
    bucket->index = 0;

    for(size_t i = 0; i < t_clusters; i++)
    {
        struct peachvfs_bucket_cluster_desc* desc = 
            (struct peachvfs_bucket_custer_desc*)(&bucket->data[i]);
        desc->flags = PEACHVFS_BUCKET_CLUSTER_FREE;
    }

    // 20 - (20 clusters)
    size_t t_clusters_table_size = t_clusters * sizeof(struct peachvfs_bucket_cluster_desc);
    if ((t_clusters_table_size % hdr->c_size) != 0)
    {
        // 20 -> 4096
        t_clusters_table_size += (hdr->c_size - (t_clusters_table_size % hdr->c_size));
    }

    // 4096 / 4096 = 1
    size_t t_clusters_for_cluster_table = t_clusters_table_size / hdr->c_size;
    for(size_t i = 0; i < t_clusters_for_cluster_table; i++)
    {
        struct peachvfs_bucket_cluster_desc* desc = (struct peachvfs_bucket_cluster_desc*)(&bucket->data[i]);
        desc->flags = PEACHVFS_BUCKET_CLUSTER_RESERVED;
    }

    table_entry->type = type;
    table_entry->b_offset = start_byte;
    table_entry->e_offset = end_byte;

    if (bucket_out)
    {
        *bucket_out = bucket;
    }
out:
    return res;
}
int peachvfs_fs_bucket_fs_metadata_create(struct peachvfs_instance* instance, size_t size, struct peachvfs_bucket** bucket_out)
{
    int res = 0;

    struct peachvfs_bucket* bucket = NULL;
    res = peachvfs_fs_bucket_create(instance, PEACHVFS_BUCKET_TYPE_FILE_METADATA, size, &bucket);
    if (res < 0)
    {
        goto out;
    }

    if (bucket_out)
    {
        *bucket_out = bucket;
    }
out:
    return res;
}

int peachvfs_create_fs(struct peachvfs_instance* instance)
{
    int res = 0;
    size_t medium_size = 0;
    size_t fixed_bucket_size;
    size_t format_overhead;
    struct peachvfs_header* hdr = peachvfs_hdr(instance);
    if (!hdr)
    {
        return -1;
    }

    instance->inode_no = 100000;
    medium_size = instance->max_size;
    size_t metadata_bucket_size = 1024 * 1024 * 150;
    size_t journal_bucket_size = 1024*1024*100;
    fixed_bucket_size = metadata_bucket_size + journal_bucket_size;
    format_overhead = sizeof(struct peachvfs_header) + 
                    (3 * sizeof(struct peachvfs_bucket));

    if (medium_size <= fixed_bucket_size + format_overhead)
    {
        return -ENOSPC;
    }

    size_t data_region_size = medium_size - fixed_bucket_size - format_overhead;
    hdr->sig = PEACHVFS_SIGNATURE;
    hdr->version = PEACHVFS_VERSION_NUMBER;
    hdr->c_size = PEACHVFS_CLUSTER_SIZE;
    hdr->file_slots_per_table = PEACHVFS_DEFAULT_FILE_SLOTS_PER_TABLE;
    peachvfs_address_invalidate(&hdr->root_dir_addr);
    peachvfs_address_invalidate(&hdr->journal_addr.addr);
    hdr->journal_addr.size = 0;

    res = peachvfs_fs_bucket_fs_metadata_create(instance, metadata_bucket_size, NULL);
    if (res < 0)
    {
        goto out;
    }

    // create buckets...
    res = peachvfs_flush(instance);
out:
    return res;
}


int peachvfs_create(const char* filename, size_t medium_size)
{
    int res = 0;
    struct peachvfs_instance* instance = NULL;
    char* map = MAP_FAILED;

    int fd = open(filename, O_RDWR | O_CREAT | O_TRUNC, 0644);
    if (fd == -1)
    {
        res = fd;
        goto out;
    }

    if (ftruncate(fd, medium_size) == -1)
    {
        res = -1;
        goto out;
    }

    map = mmap(
        NULL,
        medium_size,
        PROT_READ | PROT_WRITE,
        MAP_SHARED,
        fd,
        0
    );

    if (map == MAP_FAILED)
    {
        res = -1;
        goto out;
    }

    instance = calloc(1, sizeof(struct peachvfs_instance));
    if (!instance)
    {
        res = -ENOMEM;
        goto out;
    }


    instance->map =  map;
    instance->fd = fd;
    instance->max_size = medium_size;
    res = peachvfs_create_fs(instance);

out:
    if (map != MAP_FAILED)
    {
        munmap(map, medium_size);
    }

    if (fd >= 0)
    {
        close(fd);;
    }

    if (instance)
    {
        free(instance);
    }
    return res;
}