#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lib/peachvfs.h"

int peachvfs_option_create_fs(int argc, char** argv)
{
    const char* filename = argv[2];
    int res = peachvfs_create(filename, 1024UL * 1024UL * 1024UL);
    if (res < 0)
    {
        fprintf(stderr, "Failed to create the filesystem: %d\n", res);
    }

    return res;
}

int main(int argc, char** argv)
{
    return peachvfs_option_create_fs(argc, argv);
}