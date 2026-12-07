#include "kpeachvfs.h"
#include "bucket.h"
#include "disk_ptr.h"
#include <linux/signal.h>

struct peachvfs_bucket* peachvfs_bucket_from_index(struct peachvfs_instance* instance,
                                                   uint64_t bucket_index)

{
    int  res = 0;

    struct peachvfs_bucket* bucket = NULL;
    struct peachvfs_header* hdr = peachvfs_hdr(instance);
    if (bucket_index >= hdr->t_buckets)
    {
        return NULL;
    }
    bucket = kzalloc(sizeof(*bucket), GFP_KERNEL);
    if (!bucket)
    {
        res =-ENOMEM;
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

int peachvfs_fs_bucket_empty(struct peachvfs_instance*  instance, struct peachvfs_bucket* bucket)
{
    int res = 0;
    PEACHVFS_DISK_PTR struct peachvfs_bucket_cluster_desc* descs = NULL;
    //   5837327 + 100 = &bucket->data[0], 48543857
    uint64_t data_addr = bucket->range.begin + offsetof(struct peachvfs_bucket, data);
    // ff, 00, 00, 
    descs = peachvfs_disk_ptr_new_load(instance, data_addr, bucket->t_clusters);
    if(!descs)
    {
        res = -EIO;
        goto out;
    }

    for (int i = 0; i < bucket->t_clusters; i++)
    {
        struct peachvfs_bucket_cluster_desc* desc = &descs[i];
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
int peachvfs_fs_clusters_set_flag(struct peachvfs_instance* instance, 
                                    struct peachvfs_address* cds_addr,
                                    struct peachvfs_address* cde_addr,
                                    int flag)
{
    int res = 0;
    struct peachvfs_bucket* bucket = NULL;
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
    t_blocks = e_cluster - s_cluster +1;

    for(ssize_t i = s_cluster; i <= e_cluster; i++)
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

    if ((flag & PEACHVFS_BUCKET_CLUSTER_FREE ) && 
        bucket->type == PEACHVFS_BUCKET_TYPE_BINARY_DATA)
    {
        // TODO CREATE TTHIS FUNCTION
        res= peachvfs_fs_available_blocks_increase(instance, t_blocks);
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

