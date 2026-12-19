/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Copyright (C) 2026 Daniel McCarthy */
/* Module 1 course: https://dragonzap.com/course/linux-kernel-development-build-a-virtual-filesystem-module-1?tracking=github */

#ifndef BUCKET_H
#define BUCKET_H

#include <linux/types.h>
struct peachvfs_bucket* peachvfs_bucket_from_index(struct peachvfs_instance* instance,
                                                   uint64_t bucket_index);
#endif