#include <linux/dcache.h>
#include <linux/fs.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/pagemap.h>
#include <linux/slab.h>
#include <linux/statfs.h>
#include <linux/string.h>
#include <linux/uaccess.h>

#define TESTVFS_NAME "testvfs"
#define TESTVFS_MAGIC 0x74667673
#define TESTVFS_FILE_NAME "test.txt"
#define TESTVFS_INITIAL_TEXT "hello world"
#define PEACHVFS_MAX_CONTENT PAGE_SIZE

struct testvfs_sb_info
{
    struct inode* file_inode;
    char content[TESTVFS_MAX_CONTENT];
    size_t content_len;
    struct mutex lock;
};

static inline struct testvfs_sb_info* testvfs_sb(struct super_block* sb)
{
    return sb->s_fs_info;
}

static int testvfs_fill_super(struct super_block* sb, void* data, int silent)
{
    // private data of super_block
    struct testvfs_sb_info* sbi;
    struct inode* root_inode;
    struct inode* file_inode;

    // /mnt/test  

    sbi = kzalloc(sizeof(*sbi), GFP_KERNEL);
    if (!sbi)
    {
        return -ENOMEM;
    }

    mutex_init(&sbi->lock)
    memcpy(sbi->content, TESTVFS_INITIAL_TEXT, sizeof(TESTVFS_INITIAL_TEXT)-1);
    sbi->content_len = sizeof(TESTVFS_INITIAL_TEXT) -1;

    sb->s_magic = TESTVFS_MAGIC;
    sb->s_blocksize = PAGE_SIZE;
    sb->s_blocksize_bits = PAGE_SHIFT;
    sb->s_op = &testvfs_super_ops;
    sb->s_time_gran = 1;

    // void* 
    sb->s_fs_info = sbi;

    root_inode = testvfs_make_inode(sb, S_IFDIR | 0755);
    if (!root_inode)
    {
        return -ENOMEM;
    }

    root_inode->i_op = &testvfs_dir_inode_ops;
    root_inode->i_fop = &testvfs_dir_ops;

    sb->s_root = d_make_root(root_inode);
    if (!sb->s_root)
    {
        return -ENOMEM;
    }

    file_inode = testvfs_make_inode(sb, S_IFREG | 0666);
    if (!file_inode)
    {
        return -ENOMEM;
    }

    file_inode->i_op = &testvfs_file_inode_ops;
    file_inode->i_fop = &testvfs_file_ops;
    i_size_write(file_inode, sbi->content_len);
    set_nlink(file_inode, 1);
    sbi->file_inode = file_inode;

    return 0;

}

static struct dentry* testvfs_mount(struct file_system_type* type,
                                    int flags, 
                                    const char* dev_name, void* data)
{
    return mount_nodev(type, flags, data, testvfs_fill_super);
}

static struct file_system_type testvfs_type = {
    .owner = THIS_MODULE,
    .name = TESTVFS_NAME,
    .mount = testvfs_mount,
    .kill_sb = testvfs_kill_sb;
};
static int __init testvfs_init(void)
{
    int ret;
    ret = register_filesystem(&testvfs_type);
    if (ret)
    {
        pr_err("testvfs: register_filesystem failed %d\n", ret)
        return ret;
    }

    pr_info("tstvfs: register\n", __FUNCTION__);
    return 0;
}

static void __exit testvfs_exit(void)
{
    unregister_filesystem(&testvfs_type);
    pr_info("testvfs: unregistered\n");
}


module_init(testvfs_init);
module_exit(testvfs_exit);