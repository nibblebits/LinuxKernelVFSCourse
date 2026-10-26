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

int peachvfs_fs_bucket_fs_journal_create(struct peachvfs_instance* instance, size_t journal_bucket_size)
{
    int res = 0;
    res = peachvfs_fs_bucket_create(instance, PEACHVFS_BUCKET_TYPE_JOURNAL, journal_bucket_size, NULL);
    if (res < 0)
    {
        goto out;
    }
out:
    return res;
}

void* peachvfs_fs_bucket_cluster_find_free_in_bucket(struct peachvfs_instance* instance,
                                                    size_t bytes,
                                                    struct peachvfs_bucket* bucket, 
                                                    struct peachvfs_address* s_addr_out,
                                                    struct peachvfs_address* e_addr_out,
                                                    int flags,
                                                    uint64_t* max_possible_bytes_out,
                                                    uint64_t alignment)
{
    void* cluster_addr = NULL;
    void* cluster_end_addr = NULL;
    struct peachvfs_header* hdr = peachvfs_hdr(instance);
    size_t run_start = 0;
    size_t run_length = 0;
    size_t best_run_length = 0;
    bool is_run = false;
    if (alignment > 0)
    {
        bytes = peachvfs_align_value(bytes, alignment);
    }

    size_t t_clusters_needed = bytes / hdr->c_size;
    struct peachvfs_address s_addr = {0};
    struct peachvfs_address e_addr = {0};
    // 5000 1 and 1/2 clusters -> round to 2 
    if ((bytes % hdr->c_size) != 0)
    {
        t_clusters_needed++;
    }

    if (t_clusters_needed == 0)
    {
        goto out;
    }

    // clsuter table inside bucket->data[0] -> bucket->data[t_clusters-1] -> IS REAL BUCKET DATA
    for(size_t i = 0; i < bucket->t_clusters; i++)
    {
        struct peachvfs_bucket_cluster_desc* desc = 
            peachvfs_bucket_cluster_desc_get(bucket, i);
        if (desc->flags & PEACHVFS_BUCKET_CLUSTER_FREE)
        {
            if (!in_run)
            {
                run_start = i;
                run_length = 0;
                is_run = true;
            }
            run_length++;
            if (run_length > best_run_length)
            {
                best_run_length = run_length;
            }
            if (run_length >= t_clusters_needed)
            {
                cluster_addr = ((void*)&bucket->data[i]) + (run_start * hdr->c_size);
                break;
            }
        }
        else
        {
            in_run = false;
            run_length = 0;
        }
    }

    if (cluster_addr)
    {
        if(alignment > 0)
        {
            cluster_addr = peachvfs_align_ptr(cluster_addr, alignment);
        }

        cluster_end_addr = cluster_addr + ((t_clusters_needed -1) * hdr->c_size);
    }
    peachvfs_address_invalidate(&s_addr);
    peachvfs_address_invalidate(&e_addr);

    if (cluster_addr)
    {
        peachvfs_address_from_ptr(instance, cluster_addr, &s_addr);
        peachvfs_address_from_ptr(instance, cluster_end_addr, &e_addr);
        if (flags & PEACHVFS_CLUSTER_SEARCH_FLAG_MARK_FOUND_TAKEN)
        {
            peachvfs_fs_clusters_unset_flag(instance, &s_addr, &e_addr, PEACHVFS_BUCKET_CLUSTER_FREE);
        }
    }

    if (max_possible_bytes_out)
    {
        *max_possible_bytes_out = best_run_length* hdr->c_size;
    }

    if (s_addr_out)
    {
        *s_addr_out = s_addr;
    }

    if (e_addr_out)
    {
        *e_addr_out = e_addr;
    }
    return cluster_addr;
}

struct peachvfs_bucket* peachvfs_fs_bucket_from_desc(struct peachvfs_instance* instance,
                                                    struct peachvfs_bucket_table_entry* bucket_table_entry)
{
    return (struct peachvfs_bucket* bucket) peachvfs_offset_ptr(instance, bucket_table_entry->b_offset);
}

struct peachvfs_bucket* peachvfs_bucket_from_ptr(struct peachvfs_instance* instance, void* ptr)
{
    struct peachvfs_bucket* bucket = NULL;
    struct peachvfs_header* hdr = peachvfs_hdr(instance);
    // 1000000   (1000010 ) 
    // rel_ptr = 0x10
    void* rel_ptr = (void*)(ptr-instance->map);
    uint64_t rel_int = (uint64_t) rel_ptr;

    for(size_t i = 0; i < hdr->t_buckets; i++ )
    {
        struct peachvfs_bucket_table_entry* entry = &hdr->b_entries[i];
        if (rel_int >= entry->b_offset && rel_int <= entry->e_offset)
        {
            return peachvfs_fs_bucket_from_desc(instance, entry);
        }
    }

    return NULL;
}

int peachvfs_address_from_ptr(struct peachvfs_instance* instance, 
                            void* ptr, struct peachvfs_address* address_out)

{
    int res = 0;
    struct peachvfs_address result_addr = {0};
    uint64_t remaining_offset = 0;
    struct peachvfs_header* hdr = peachvfs_hdr(instance);
    if (ptr == NULL)
    {
        peachvfs_address_invalidate(address_out);
        goto out;
    }

    struct peachvfs_bucket* bucket = peachvfs_bucket_from_ptr(instance, ptr);
    if (!bucket)
    {
        res = -1;
        goto out;
    }

    remaining_offset = (uint64_t)(ptr - (void*) (&bucket->data[0]));
    uint64_t cluster_index = remaining_offset / hdr->c_size;
    uint64_t offset = remaining_offset % hdr->c_size;
    
    address_out->bucket_index = bucket->index;
    address_out->cluster_index = cluster_index;
    address_out->offset = offset;

out:
    return res;
}
int peachvfs_fs_file_find_cluster_with_free_slots(struct peachvfs_instance* instance, size_t t_slots,
                                                 struct peachvfs_address* address_out)
{
    int res = 0;
    struct peachvfs_bucket_iter bucket_iter = {0};
    size_t t_bytes = t_slots * sizeof(struct peachvfs_file);
    res = peachvfs_fs_bucket_iter_begin(instance, PEACHVFS_BUCKET_TYPE_FILE_METADATA,
                                    &bucket_iter);
    if (res < 0)
    {
        goto out;
    }

    res = peachvfs_fs_bucket_iter_find_next(instance, &bucket_iter);
    while(res >= 0)
    {
        struct peachvfs_bucket* bucket = bucket_iter.bucket;

        void* data = peachvfs_fs_bucket_cluster_find_free_in_bucket(instannce,
                                                                    t_bytes,
                                                                    bucket,
                                                                    NULL,
                                                                    NULL,
                                                                    PEACHVFS_CLUSTER_SEARCH_FLAG_MARK_FOUND_TAKEN,
                                                                    NULL,
                                                                    0
                                                                );
        if(data)
        {
            struct peachvfs_address tmp_addr = {0};
            res = peachvfs_address_from_ptr(instance, data, &tmp_addr);
            if (res < 0)
            {
                goto out;
            }

            if (address_out)
            {
                *address_out = tmp_addr;
            }
            res = 0;
            break;
        }
        res = peachvfs_fs_bucket_iter_find_next(instance, &bucket_iter);
    }
out:
    return res;
}
int peachvfs_fs_setup_directory_data(struct peachvfs_instance* instance, struct peachvfs_address* table_addr_out)
{
    int res = 0;

    struct peachvfs_header* hdr = peachvfs_hdr(instance);
    struct peachvfs_address dir_cluster_data_addr = {0};
    res = peachvfs_fs_file_find_cluster_with_free_slots(instance, hdr->file_slots_per_table, 
                                                     &dir_cluster_data_addr);
    if (res < 0)
    {
        goto out;
    }

}
int peachvfs_fs_setup_directory_data_region_for_file(struct peachvfs_instance* instance, struct peachvfs_file* dir_file)
{
    int res = 0;
    struct peachvfs_address table_addr = {0};
    res = peachvfs_fs_setup_directory_data_region(instance, &table_addr);
    if (res < 0)
    {
        goto out;
    }
    dir_file->data.addr = table_addr;

out:
    return res;
}

int peachvfs_fs_create_root_directory(struct peachvfs_instance* instance, int permissions, struct peachvfs_file** root_dir_out) 
{
    int res = 0;
    struct peachvfs_bucket_cluster_desc cluster_desc = {0};
    struct peachvfs_address dir_cluster_data_addr = {0};
    struct peachvfs_header* hdr = peachvfs_hdr(instance);
    struct peachvfs_address root_dir_table_addr = {0};
    res = peachvfs_fs_setup_directory_data_region(instance, &root_dir_table_addr);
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
   
    res = peachvfs_fs_bucket_create(instance, PEACHVFS_BUCKET_TYPE_BIANRY_DATA, data_region_size, NULL);
    if (res < 0)
    {
        goto out;
    }

    res = peachvfs_fs_bucket_fs_journal_create(instance, journal_bucket_size);
    if (res < 0)
    {
        goto out;
    }

    struct peachvfs_file* dir_file = NULL;
    res = peachvfs_fs_create_root_directory(instance, 0755, &dir_file);
    if (res <0)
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