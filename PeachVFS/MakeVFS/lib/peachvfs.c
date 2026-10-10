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