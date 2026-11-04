#include <linux/string.h>
#include <linux/errno.h>
#include <linux/stddef.h>

#include <linux/string.h>
#include <linux/fs.h>
#include <linux/statfs.h>

#include "kpeachvfs.h"

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Daniel McCarthy");
MODULE_DESCRIPTION("PeachVFS Kernel Module Original Author Daniel McCarthy");
MODULE_VERSION("1.0");

static int peachvfs_fill_super(struct super_block* sb, struct fs_context* context)
{
    int res = 0;
    return res;
}
int peachvfs_fs_cops_get_tree(struct fs_context* fc)
{
    return get_tree_bdev(fc, peachvfs_fill_super);
}

void peachvfs_cops_free(struct fs_context* context)
{

}

struct fs_context_operations peachvfs_context_ops = {
    .get_tree = peachvfs_fs_cops_get_tree,
    .free = peachvfs_cops_free,
    .parse_param = NULL,
    .reconfigure  = NULL,
};

int peachvfs_fs_context_init(struct fs_context* context)
{
    context->ops = &peachvfs_context_ops;
    return 0;
}

static struct file_system_type peachvfs_fs_type = {
    .owner = THIS_MODULE,
    .name="peachvfs",
    .kill_sb=kill_block_super,
    .init_fs_context = peachvfs_fs_context_init
};

static int __init peachvfs_init(void)
{
    printk(KERN_INFO "peachvfs: registering filesystem\n");
    return register_filesystem(&peachvfs_fs_type);
}
static void __exit peachvfs_exit(void)
{
    printk(KERN_INFO "PEACHVFS: Exiting,  module unloaded\n");
    unregister_filesystem(&peachvfs_fs_type);
}
module_init(peachvfs_init);
module_exit(peachvfs_exit);