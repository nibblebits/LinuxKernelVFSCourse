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

int peachvfs_create_fs(struct peachvfs_instance* instance)
{
    int res = 0;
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