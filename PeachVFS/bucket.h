#ifndef BUCKET_H
#define BUCKET_H

#include <linux/types.h>
struct peachvfs_bucket* peachvfs_bucket_from_index(struct peachvfs_instance* instance,
                                                   uint64_t bucket_index);
#endif