// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Daniel McCarthy
// Module 1 course: https://dragonzap.com/course/linux-kernel-development-build-a-virtual-filesystem-module-1?tracking=github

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


// 200 % 4096 != 0 == TRUE 
// (val % alignment) = (4096-200) (WHATEVER)
// 200 + WHATEVER = 4096 
uint64_t peachvfs_align_value(uint64_t val, uint64_t alignment)
{
    if ((val % alignment) != 0)
    {
        val += (alignment - (val % alignment));
    }

    return val;
}

void* peachvfs_align_ptr(void* ptr, uint64_t alignment)
{
    return (void*) peachvfs_align_value((uint64_t)ptr, alignment);    
}


int peachvfs_fs_clusters_unset_flag(struct peachvfs_instance* instance,
                                    struct peachvfs_address* cds_addr,
                                    struct peachvfs_address* cde_addr,
                                    int flag)
{
    int res = 0;
    if (cds_addr->bucket_index != cde_addr->bucket_index)
    {
        res = -1;
        goto out;
    }

    struct peachvfs_bucket* bucket = peachvfs_bucket_ptr(instance, cds_addr->bucket_index);
    uint64_t s_cluster = cds_addr->cluster_index;
    uint64_t e_cluster = cde_addr->cluster_index;
    if (!bucket || s_cluster > e_cluster || e_cluster >= bucket->t_clusters)
    {
        res = -1;
        goto out;
    }

    for(size_t i = s_cluster; i <= e_cluster; i++)
    {
        struct peachvfs_bucket_cluster_desc* desc = peachvfs_bucket_cluster_desc_get(bucket, i);
        desc->flags &= ~flag;
    }
out:
    return res;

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

void* peachvfs_fs_pos_ptr(struct peachvfs_instance* instance, off_t offset)
{
    return (void*) instance->map+offset;
}

int peachvfs_fs_bucket_create(struct peachvfs_instance* instance, int type, size_t size, struct peachvfs_bucket** bucket_out)
{
    int res = 0;
    size_t start_byte = 0;
    size_t end_byte = 0;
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
            (struct peachvfs_bucket_cluster_desc*)(&bucket->data[i]);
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

struct peachvfs_bucket_cluster_desc* peachvfs_bucket_cluster_desc_get(struct peachvfs_bucket* bucket,
                                                                     size_t index)
{
    size_t t_clusters = bucket->t_clusters;
    if (index >= t_clusters)
    {
        return NULL;
    }

    struct peachvfs_bucket_cluster_desc* desc = (struct peachvfs_bucket_cluster_desc*)(&bucket->data[0]);
    return &desc[index];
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
    bool in_run = false;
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
                in_run = true;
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

out:
    return cluster_addr;
}

struct peachvfs_bucket* peachvfs_fs_bucket_from_desc(struct peachvfs_instance* instance,
                                                    struct peachvfs_bucket_table_entry* bucket_table_entry)
{
    return (struct peachvfs_bucket*) peachvfs_offset_ptr(instance, bucket_table_entry->b_offset);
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

int peachvfs_fs_bucket_iter_begin(struct peachvfs_instance* instance, int type,
                                  struct peachvfs_bucket_iter* bucket_iter_out)
{
    int res = 0;
    bucket_iter_out->bucket = NULL;
    bucket_iter_out->index = -1;
    bucket_iter_out->type = type;
    return res;
}


struct peachvfs_bucket* peachvfs_fs_bucket_iter_bucket(struct peachvfs_bucket_iter* bucket_iter)
{
    return bucket_iter->bucket;
}

int peachvfs_fs_bucket_iter_find_next(struct peachvfs_instance* instance, 
                                struct peachvfs_bucket_iter* bucket_iter_out)
{
    int res = 0;

    struct peachvfs_bucket* bucket = NULL;
    size_t index = 0;
    struct peachvfs_header* hdr = peachvfs_hdr(instance);
    struct peachvfs_bucket_iter* bucket_iter = bucket_iter_out;
    for(size_t i = bucket_iter->index+1; i < hdr->t_buckets; i++)
    {
        struct peachvfs_bucket_table_entry* bucket_entry = &hdr->b_entries[i];
        if (bucket_entry->type == bucket_iter->type)
        {
            bucket = peachvfs_fs_bucket_from_desc(instance, bucket_entry);
            index = i;
            break;
        }
    }
    if (!bucket)
    {
        res = -1;
        goto out;
    }

    bucket_iter->bucket = bucket;
    bucket_iter->index = index;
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

        void* data = peachvfs_fs_bucket_cluster_find_free_in_bucket(instance,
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

struct peachvfs_bucket* peachvfs_bucket_ptr(struct peachvfs_instance* instance, off_t bucket_index)
{
    struct peachvfs_header* hdr = peachvfs_hdr(instance);
    if (bucket_index >= hdr->t_buckets)
    {
        return NULL;
    }

    return (struct peachvfs_bucket*)(instance->map + hdr->b_entries[bucket_index].b_offset);
}
bool peachvfs_address_valid(struct peachvfs_address* address)
{
    return address->bucket_index != -1;
}

void* peachvfs_bucket_cluster_ptr(struct peachvfs_instance* instance, struct peachvfs_bucket* bucket, off_t cluster_index)
{
    if (cluster_index >= bucket->t_clusters)
    {
        return NULL;
    }

    struct peachvfs_header* hdr = peachvfs_hdr(instance);
    off_t cluster_offset = cluster_index * hdr->c_size;
    return (void*)(&bucket->data[cluster_offset]);
}

void* peachvfs_address_ptr(struct peachvfs_instance* instance, struct peachvfs_address* addr)
{
    void* ptr = NULL;
    if (!peachvfs_address_valid(addr))
    {
        return NULL;
    }
    struct peachvfs_header* hdr = peachvfs_hdr(instance);
    void* end_map = instance->map + instance->max_size;
    struct peachvfs_bucket* bucket = peachvfs_bucket_ptr(instance, addr->bucket_index);
    if (!bucket)
    {
        return NULL;
    }

    if (addr->bucket_index == 0 &&
        addr->cluster_index == 0 &&
        addr->offset == 0)
    {
        printf("null address warning\n");
    }

    if (addr->offset >= hdr->c_size)
    {
        return NULL;
    }

    ptr = peachvfs_bucket_cluster_ptr(instance, bucket, addr->cluster_index);
    if (!ptr)
    {
        return NULL;
    }
    ptr += addr->offset;
    if (ptr >= end_map)
    {
        return NULL;
    }

    return ptr;
}

int peachvfs_fs_init_file_record(struct peachvfs_instance* instance, struct peachvfs_file* file)
{
    int res = 0;
    struct peachvfs_address metadata_addr = {0};
    res = peachvfs_address_from_ptr(instance, file, &metadata_addr);
    if (res < 0)
    {
        return res;
    }

    memset(file, 0, sizeof(*file));
    file->type = PEACHVFS_FILE_NULL;
    file->data.metadata_addr = metadata_addr;
    peachvfs_address_invalidate(&file->data.addr);

    void* ptr = peachvfs_address_ptr(instance, &metadata_addr);
    // bug check
    if (ptr != file)
    {
        return -1;
    }

    return 0;
}

void* peachvfs_fs_bucket_cluster_find_free(int bucket_type,
                                          struct peachvfs_instance* instance,
                                          size_t bytes,
                                          struct peachvfs_address* s_addr_out,
                                          struct peachvfs_address* e_addr_out,
                                          int flags,
                                          uint64_t* max_possible_bytes_out,
                                          uint64_t alignment
                                        )
{
    int res = 0;
    void* addr = NULL;
    uint64_t max_possible_bytes = 0;
    struct peachvfs_bucket_iter bucket_iter = {0};
    res = peachvfs_fs_bucket_iter_begin(instance, bucket_type, &bucket_iter);
    if (res < 0)
    {
        goto out;
    }

    res = peachvfs_fs_bucket_iter_find_next(instance, &bucket_iter);
    while(res >= 0)
    {
        struct peachvfs_bucket* bucket = bucket_iter.bucket;
        uint64_t bucket_max_possible_bytes = 0;
        addr = peachvfs_fs_bucket_cluster_find_free_in_bucket(
            instance, bytes, bucket, s_addr_out, e_addr_out, flags,
            &bucket_max_possible_bytes, alignment
        );
        if (bucket_max_possible_bytes > max_possible_bytes)
        {
            max_possible_bytes = bucket_max_possible_bytes;
        }

        if (addr)
        {
            break;
        }
        res = peachvfs_fs_bucket_iter_find_next(instance, &bucket_iter);
    }

out:
    if (max_possible_bytes_out)
    {
        *max_possible_bytes_out = max_possible_bytes;
    }
    return addr;
}
int peachvfs_file_metadata_create(struct peachvfs_instance* instance,
                                  struct peachvfs_file* file_slot,
                                  struct peachvfs_file_metadata_start** metadata_out)
{
    int res = 0;
    struct peachvfs_file_metadata_start* metadata = peachvfs_fs_bucket_cluster_find_free(
                                                    PEACHVFS_BUCKET_TYPE_FILE_METADATA,
                                                    instance,
                                                    sizeof(*metadata),
                                                    NULL,
                                                    NULL, 
                                                    PEACHVFS_CLUSTER_SEARCH_FLAG_MARK_FOUND_TAKEN,
                                                    NULL,
                                                    0);
    if (!metadata)
    {
        res = -1;
        goto out;
    }

    memset(metadata, 0, sizeof(*metadata));
    metadata->metadata.type = PEACHVFS_FILE_METADATA_START_POINT;
    res = peachvfs_address_from_ptr(instance, metadata, &file_slot->data.addr);
    if (res < 0)
    {
        goto out;
    }

    if (metadata_out)
    {
        *metadata_out = metadata;
    }

out:
    return res;
}
int peachvfs_fs_setup_file_cluster(struct peachvfs_instance* instance,
                                struct peachvfs_address* addr,
                                uint64_t file_slots_per_table)
{
    int res = 0;
    struct peachvfs_file* ptr_base = peachvfs_address_ptr(instance, addr);
    if (!ptr_base)
    {
        return -1;
    }

    struct peachvfs_file* start_point = &ptr_base[0];
    struct peachvfs_file* null_file = &ptr_base[1];

    for (int i = 0; i < file_slots_per_table; i++)
    {
        peachvfs_fs_init_file_record(instance, &ptr_base[i]);
        ptr_base[i].type = PEACHVFS_FILE_NULL;
    }

    peachvfs_fs_init_file_record(instance, start_point);
    start_point->type = PEACHVFS_FILE_METADATA_START_POINT;
    struct peachvfs_file_metadata_start* start_point_metadata = NULL;
    res = peachvfs_file_metadata_create(instance, start_point, &start_point_metadata);
    if (res < 0)
    {
        goto out;
    }

    start_point_metadata->metadata.t_slots = file_slots_per_table;
    peachvfs_address_invalidate(&start_point_metadata->metadata.last_entry_addr);

out:
    return res;
}
int peachvfs_fs_setup_directory_data_region(struct peachvfs_instance* instance, struct peachvfs_address* table_addr_out)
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

    res = peachvfs_fs_setup_file_cluster(instance, &dir_cluster_data_addr, hdr->file_slots_per_table);
    if (res < 0)
    {
        goto out;
    }

    *table_addr_out = dir_cluster_data_addr;
out:
    return res;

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
    if (res < 0)
    {
        goto out;
    }

    struct peachvfs_file* dir_entry = peachvfs_fs_bucket_cluster_find_free(
        PEACHVFS_BUCKET_TYPE_FILE_METADATA, instance, 
        sizeof(*dir_entry), NULL, NULL, PEACHVFS_CLUSTER_SEARCH_FLAG_MARK_FOUND_TAKEN, NULL, 0);
    if (!dir_entry)
    {
        res = -1;
        goto out;
    }

    peachvfs_fs_init_file_record(instance, dir_entry);
    dir_entry->type = PEACHVFS_FILE_DIRECTORY;
    dir_entry->permissions = 0777;
    dir_entry->data.addr = root_dir_table_addr;

    res = peachvfs_address_from_ptr(instance, dir_entry, &hdr->root_dir_addr);
    if (res < 0)
    {
        goto out;
    }

    if (root_dir_out)
    {
        *root_dir_out = dir_entry;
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
    size_t t_avail_blocks = data_region_size / PEACHVFS_CLUSTER_SIZE;
    hdr->sig = PEACHVFS_SIGNATURE;
    hdr->version = PEACHVFS_VERSION_NUMBER;
    hdr->c_size = PEACHVFS_CLUSTER_SIZE;
    hdr->t_blocks = t_avail_blocks;
    hdr->ta_blocks = t_avail_blocks;
    hdr->file_slots_per_table = PEACHVFS_DEFAULT_FILE_SLOTS_PER_TABLE;
    peachvfs_address_invalidate(&hdr->root_dir_addr);
    peachvfs_address_invalidate(&hdr->journal_addr.addr);
    hdr->journal_addr.size = 0;

    res = peachvfs_fs_bucket_fs_metadata_create(instance, metadata_bucket_size, NULL);
    if (res < 0)
    {
        goto out;
    }
   
    res = peachvfs_fs_bucket_create(instance, PEACHVFS_BUCKET_TYPE_BINARY_DATA, data_region_size, NULL);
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