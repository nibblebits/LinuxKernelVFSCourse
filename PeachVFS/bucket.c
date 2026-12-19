// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Daniel McCarthy
// Module 1 course: https://dragonzap.com/course/linux-kernel-development-build-a-virtual-filesystem-module-1?tracking=github

#include "kpeachvfs.h"
#include "bucket.h"
#include "disk_ptr.h"
#include <linux/signal.h>

struct peachvfs_bucket *peachvfs_bucket_from_index(struct peachvfs_instance *instance,
                                                   uint64_t bucket_index)

{
    int res = 0;

    struct peachvfs_bucket *bucket = NULL;
    struct peachvfs_header *hdr = peachvfs_hdr(instance);
    if (bucket_index >= hdr->t_buckets)
    {
        return NULL;
    }
    bucket = kzalloc(sizeof(*bucket), GFP_KERNEL);
    if (!bucket)
    {
        res = -ENOMEM;
        goto out;
    }

    res = peachvfs_read(instance, hdr->b_entries[bucket_index].b_offset, sizeof(*bucket), bucket);
    if (res < 0)
    {
        goto out;
    }
out:
    if (res < 0)
    {
        kfree(bucket);
        bucket = NULL;
    }
    return bucket;
}

int peachvfs_fs_bucket_empty(struct peachvfs_instance *instance, struct peachvfs_bucket *bucket)
{
    int res = 0;
    PEACHVFS_DISK_PTR struct peachvfs_bucket_cluster_desc *descs = NULL;
    //   5837327 + 100 = &bucket->data[0], 48543857
    uint64_t data_addr = bucket->range.begin + offsetof(struct peachvfs_bucket, data);
    // ff, 00, 00,
    descs = peachvfs_disk_ptr_new_load(instance, data_addr, bucket->t_clusters);
    if (!descs)
    {
        res = -EIO;
        goto out;
    }

    for (int i = 0; i < bucket->t_clusters; i++)
    {
        struct peachvfs_bucket_cluster_desc *desc = &descs[i];
        if (!(desc->flags & PEACHVFS_BUCKET_CLUSTER_RESERVED))
        {
            desc->flags |= PEACHVFS_BUCKET_CLUSTER_FREE;
        }
    }
out:
    if (descs)
    {
        int flush_res = peachvfs_disk_ptr_flush_destroy(instance, descs);
        if (res >= 0 && flush_res < 0)
        {
            res = flush_res;
        }
        descs = NULL;
    }
    return res;
}

// 67500 - 68500 - Hello my name is daniel mccarthy.. text document
int peachvfs_fs_clusters_set_flag(struct peachvfs_instance *instance,
                                  struct peachvfs_address *cds_addr,
                                  struct peachvfs_address *cde_addr,
                                  int flag)
{
    int res = 0;
    struct peachvfs_bucket *bucket = NULL;
    ssize_t t_blocks = 0;
    if (cds_addr->bucket_index != cde_addr->bucket_index)
    {
        res = -ERANGE;
        goto out;
    }

    bucket = peachvfs_bucket_from_index(instance, cds_addr->bucket_index);
    if (!bucket)
    {
        res = -ENOMEM;
        goto out;
    }

    uint64_t s_cluster = cds_addr->cluster_index;
    uint64_t e_cluster = cde_addr->cluster_index;
    if (s_cluster > e_cluster || e_cluster >= bucket->t_clusters)
    {
        res = -ERANGE;
        goto out;
    }

    // 0, 0 still one cluster
    t_blocks = e_cluster - s_cluster + 1;

    for (ssize_t i = s_cluster; i <= e_cluster; i++)
    {
        uint64_t cluster_desc_disk_pos = 0;
        struct peachvfs_bucket_cluster_desc desc = {0};
        res = peachvfs_bucket_cluster_desc_get(instance, bucket, i, &desc, &cluster_desc_disk_pos);
        if (res < 0)
        {
            goto out;
        }

        if ((flag & PEACHVFS_BUCKET_CLUSTER_FREE) &&
            (desc.flags & PEACHVFS_BUCKET_CLUSTER_RESERVED))
        {
            res = -EPERM;
            goto out;
        }

        desc.flags |= flag;

        res = peachvfs_write(instance, cluster_desc_disk_pos, sizeof(desc), &desc);
        if (res < 0)
        {
            goto out;
        }
    }

    if ((flag & PEACHVFS_BUCKET_CLUSTER_FREE) &&
        bucket->type == PEACHVFS_BUCKET_TYPE_BINARY_DATA)
    {
        // TODO CREATE TTHIS FUNCTION
        res = peachvfs_fs_available_blocks_increase(instance, t_blocks);
        if (res < 0)
        {
            goto out;
        }
    }

out:
    if (bucket)
    {
        kfree(bucket);
    }
    return res;
}

int peachvfs_fs_clusters_unset_flag(struct peachvfs_instance *instance,
                                    struct peachvfs_address *cds_addr,
                                    struct peachvfs_address *cde_addr,
                                    int flag)
{
    int res = 0;
    struct peachvfs_bucket *bucket = NULL;
    ssize_t t_blocks = 0;
    if (cds_addr->bucket_index != cde_addr->bucket_index)
    {
        res = -ERANGE;
        goto out;
    }

    bucket = peachvfs_bucket_from_index(instance, cds_addr->bucket_index);
    if (!bucket)
    {
        res = -ENOMEM;
        goto out;
    }

    uint64_t s_cluster = cds_addr->cluster_index;
    uint64_t e_cluster = cde_addr->cluster_index;
    if (s_cluster > e_cluster || e_cluster >= bucket->t_clusters)
    {
        res = -ERANGE;
        goto out;
    }

    // 0, 0 still one cluster
    t_blocks = e_cluster - s_cluster + 1;

    for (ssize_t i = s_cluster; i <= e_cluster; i++)
    {
        uint64_t cluster_desc_disk_pos = 0;
        struct peachvfs_bucket_cluster_desc desc = {0};
        res = peachvfs_bucket_cluster_desc_get(instance, bucket, i, &desc, &cluster_desc_disk_pos);
        if (res < 0)
        {
            goto out;
        }

        if ((flag & PEACHVFS_BUCKET_CLUSTER_FREE) &&
            (desc.flags & PEACHVFS_BUCKET_CLUSTER_RESERVED))
        {
            res = -EPERM;
            goto out;
        }

        desc.flags &= ~flag;

        res = peachvfs_write(instance, cluster_desc_disk_pos, sizeof(desc), &desc);
        if (res < 0)
        {
            goto out;
        }
    }

    if ((flag & PEACHVFS_BUCKET_CLUSTER_FREE) &&
        bucket->type == PEACHVFS_BUCKET_TYPE_BINARY_DATA)
    {
        // TODO CREATE TTHIS FUNCTION
        res = peachvfs_fs_available_blocks_deduct(instance, t_blocks);
        if (res < 0)
        {
            goto out;
        }
    }

out:
    if (bucket)
    {
        kfree(bucket);
    }
    return res;
}

int peachvfs_fs_bucket_iter_begin(struct peachvfs_instance *instance, int type,
                                  struct peachvfs_bucket_iter *bucket_iter_out)

{
    int res = 0;
    bucket_iter_out->bucket = NULL;
    bucket_iter_out->index = -1;
    bucket_iter_out->type = type;
    return res;
}

struct peachvfs_bucket *peachvfs_fs_bucket_from_desc(struct peachvfs_instance *instance,
                                                     struct peachvfs_bucket_table_entry *bucket_table_entry)
{
    int res = 0;
    struct peachvfs_bucket *bucket = kzalloc(sizeof(*bucket), GFP_KERNEL);
    if (!bucket)
    {
        res = -ENOMEM;
        goto out;
    }

    res = peachvfs_read(instance, bucket_table_entry->b_offset, sizeof(*bucket), bucket);
    if (res < 0)
    {
        printk("%s failed to read bucket from descriptor\n", __FUNCTION__);
        goto out;
    }

out:
    if (res < 0)
    {
        if (bucket)
        {
            kfree(bucket);
            bucket = NULL;
        }
    }
    return bucket;
}

int64_t peachvfs_fs_bucket_actual_data_offset(struct peachvfs_instance *instance, struct peachvfs_bucket *bucket, uint64_t rel_offset)
{
    struct peachvfs_header *hdr = peachvfs_hdr(instance);
    int64_t t_clusters_table_size = bucket->t_clusters * sizeof(struct peachvfs_bucket_cluster_desc);
    if ((t_clusters_table_size % hdr->c_size) != 0)
    {
        t_clusters_table_size += (hdr->c_size - (t_clusters_table_size % hdr->c_size));
    }
    int64_t cluster_table_disk_end_pos = bucket->range.begin + t_clusters_table_size;
    int64_t data_at_offset_disk_pos = cluster_table_disk_end_pos + rel_offset;
    if (data_at_offset_disk_pos >= bucket->range.end)
    {
        printk("%s overflow prevenetd\n", __FUNCTION__);
        return -EINVAL;
    }

    return data_at_offset_disk_pos;
}

struct peachvfs_bucket *peachvfs_fs_bucket_iter_bucket(struct peachvfs_bucket_iter *bucket_iter)
{
    return bucket_iter->bucket;
}

int peachvfs_fs_bucket_iter_find_next(struct peachvfs_instance *instance, struct peachvfs_bucket_iter *bucket_iter_out)
{
    int res = 0;
    struct peachvfs_bucket *bucket = NULL;
    ssize_t index = 0;
    struct peachvfs_header *hdr = peachvfs_hdr(instance);
    struct peachvfs_bucket_iter *bucket_iter = bucket_iter_out;

    // Clear the old bucket from the last iteration
    if (bucket_iter->bucket)
    {
        kfree(bucket_iter->bucket);
        bucket_iter->bucket = NULL;
    }

    printk("%s bucket_index=%lld\n", __FUNCTION__, (long long)bucket_iter->index);

    for (ssize_t i = bucket_iter->index + 1; i < hdr->t_buckets; i++)
    {
        struct peachvfs_bucket_table_entry *bucket_entry = &hdr->b_entries[i];
        printk("%s bucket_entry_type=%lld\n", __FUNCTION__, (long long)bucket_entry->type);
        if (bucket_entry->type == bucket_iter->type)
        {
            bucket = peachvfs_fs_bucket_from_desc(instance, bucket_entry);
            index = i;
            break;
        }
    }

    if (!bucket)
    {
        printk("%s failed to find the next bucket t_buckets=%lld\n", __FUNCTION__, (long long)hdr->t_buckets);
        res = -1;
        goto out;
    }
    bucket_iter->bucket = bucket;
    bucket_iter->index = index;
out:
    printk("%s res=%lld\n", __FUNCTION__, (long long)res);
    return res;
}

void peaachvfs_fs_bucket_iter_finish(struct peachvfs_bucket_iter *bucket_iter)
{
    if (bucket_iter->bucket)
    {
        kfree(bucket_iter->bucket);
    }

    memset(bucket_iter, 0, sizeof(*bucket_iter));
}

int peachvfs_fs_bucket_cluster_iter_begin(struct peachvfs_instance* instance, 
                                          struct peachvfs_bucket* bucket,
                                          struct peachvfs_bucket_cluster_iter* bucket_cluster_iter_out)
{
    int64_t offset = 0;
    int res = 0;

    struct peachvfs_header* hdr = peachvfs_hdr(instance);

    off_t actual_data_offset = peachvfs_fs_bucket_actual_data_offset(instance, bucket, 0);
    if (actual_data_offset < 0)
    {
        res = -1;
        goto out;
    }

    off_t cluster_index = actual_data_offset / hdr->c_size;
    struct peachvfs_address addr = {0};
    addr.bucket_index = bucket->index;
    addr.cluster_index = cluster_index;
    addr.offset = 0;
    bucket_cluster_iter_out->addr = addr;
    bucket_cluster_iter_out->bucket = bucket;

out:
    return res;
}

int peachvfs_fs_bucket_cluster_iter_addr(struct peachvfs_instance* instance, 
    struct peachvfs_bucket_cluster_iter* cluster_iter, uint64_t* abs_disk_offset_out)
{
    long res = peachvfs_address_to_disk_offset(instance, &cluster_iter->addr);
    if (res < 0)
    {
        return res;
    }

    *abs_disk_offset_out = res;
    return 0;
}

int peachvfs_fs_bucket_cluster_next(struct peachvfs_bucket_cluster_iter* cluster_iter)
{
    cluster_iter->addr.offset = 0;
    cluster_iter->addr.cluster_index++;
    return 0;
}

int peachvfs_fs_bucket_cluster_find_free(int bucket_type, struct peachvfs_instance* instance,
                                        ssize_t bytes, struct peachvfs_address* s_addr_out,
                                        struct peachvfs_address* e_addr_out,
                                        int flags,
                                        uint64_t* max_possible_bytes_out,
                                        uint64_t* addr_offset_out
                                    )
{
    int res;
    int allocation_res = -ENOSPC;
    uint64_t max_possible_bytes = 0;
    struct peachvfs_bucket_iter bucket_iter = {0};
    if (bytes <= 0)
    {
        return -EINVAL;
    }

    if (max_possible_bytes_out)
    {
        *max_possible_bytes_out = 0;
    }

    res = peachvfs_fs_bucket_iter_begin(instance, bucket_type, &bucket_iter);
    if (res < 0)
    {
        goto out;
    }

    while(peachvfs_fs_bucket_iter_find_next(instance, &bucket_iter) >= 0)
    {
        struct peachvfs_bucket* bucket = bucket_iter.bucket;
        uint64_t bucket_max_possible_bytes = 0;
        res = peachvfs_fs_bucket_cluster_find_free_in_bucket(
            instance, bytes, bucket, s_addr_out, e_addr_out,  flags,
            &bucket_max_possible_bytes, addr_offset_out);
        if (bucket_max_possible_bytes > max_possible_bytes)
        {
            max_possible_bytes = bucket_max_possible_bytes;
        }

        if (res >= 0)
        {
            allocation_res = 0;
            break;
        }

        if (res != -ENOSPC)
        {
            allocation_res = res;
            break;
        }    
    }

    res = allocation_res;
    if (max_possible_bytes_out)
    {
        max_possible_bytes_out = max_possible_bytes;
    }
    peachvfs_fs_bucket_iter_finish(&bucket_iter);

out:
    return res;
}

void* peachvfs_fs_bucket_cluster_find_free_load(int bucket_type, struct peachvfs_instance* instance,
                                                ssize_t bytes, struct peachvfs_address* s_addr_out,
                                                struct peachvfs_address* e_addr_out,
                                                int flags,
                                                uint64_t* max_possible_bytes_out,
                                                uint64_t* addr_offset_out
                                            )
{
    int res = 0;
    PEACHVFS_DISK_PTR void* mem = NULL;
    uint64_t data_offset = 0;
    struct peachvfs_address local_s_addr = {0};
    struct peachvfs_address local_e_addr = {0};
    struct peachvfs_address* actual_s_addr = s_addr_out ? s_addr_out: &local_s_addr;
    struct peachvfs_address* actual_e_addr = e_addr_out  ? e_addr_out : &local_e_addr;

    res = peachvfs_fs_bucket_cluster_find_free(bucket_type, instance, bytes,
                                                actual_s_addr, actual_e_addr,
                                            flags, max_possible_bytes_out, &data_offset);
    if (res < 0)
    {
        return ERR_PTR(res);
    }

    mem = peachvfs_disk_ptr_new(instance, data_offset, bytes);
    if (!mem)
    {
        res = -ENOMEM;
        goto out;
    }

    if (addr_offset_out)
    {
        *addr_offset_out = data_offset;
    }

out:
    if (res < 0)
    {
        if (mem)
        {
            peachvfs_disk_ptr_destory(mem);

            if (flags & PEACHVFS_CLUSTER_SEARCH_FLAG_MARK_FOUND_TAKEN)
            {
                peachvfs_fs_clusters_set_flag(instance, actual_s_addr, 
                            actual_e_addr, PEACHVFS_BUCKET_CLUSTER_FREE);

            }

            return ERR_PTR(res);
        }
    }

    return mem;
}

uint64_t peachvfs_bucket_cluster_table_addr(struct peachvfs_instance* instance, struct peachvfs_bucket* bucket)
{
    return bucket->range.begin + offsetof(struct peachvfs_bucket, data);
}