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

static struct inode* testvfs_make_inode(struct super_block* sb, umode_t mode)
{
    struct inode* inode = new_inode(sb);
    struct timespec64 now;

    if (!inode)
    {
        return NULL;
    }


    inode->i_ino = get_next_ino();
    // 0755 | DIRECTORY 
    inode->i_mode = mode;
    inode->i_uid = GLOBAL_ROOT_UID;
    inode->i_gid = GLOBAL_ROOT_GID;


    now = current_time(inode);
    inode_set_atime_to_ts(inode, now);
    inode_set_mtime_to_ts(inode, now);
    inode_set_ctime_to_ts(inode, now);
    return inode;

}

static int testvfs_statfs(struct dentry* dentry, struct kstatfs* buf)
{
    buf->f_type = TESTVFS_MAGIC;
    buf->f_bsize = PAGE_SIZE;
    buf->f_blocks = 1;
    buf->f_bfree = 0;
    buf->f_bavail = 0;
    buf->f_files = 2;
    buf->f_ffree = 0;
    buf->f_namelen = NAME_MAX;
    buf->f_frsize = PAGE_SIZE;
    return 0;
}

static const struct super_operations testvfs_super_ops = {
    .statvfs = testvfs_statfs,
    .drop_inode = generic_delete_inode
};

// test.txt -> (INODE = NULL)
// test.txt -> (INODE = test.txt inode)
static struct dentry* testvfs_lookup(struct inode* dir, struct dentry* dentry,
                                    unsigned int flags)
{
    struct testvfs_sb_info* sbi  = testvfs_sb(dir->i_sb);
    struct inode* inode = NULL;

    if (dentry->d_name.len == strlen(TESTVFS_FILE_NAME) &&
        !memcmp(dentry->d_name.name, TESTVFS_FILE_NAME, strlen(TESTVFS_FILE_NAME)))
    {
        inode = igrab(sbi->file_inode);
        if (!inode)
        {
            return ERR_PTR(-EIO);
        }

        return d_splice_alias(inode, dentry);
    }

    d_add(dentry, NULL);
    return NULL;
}

static int testvfs_getattr(struct mnt_idmap* idmap, const struct path* path,
                           struct kstat* stat, u32 request_mask,
                            unsigned int query_flags)
{
    struct inode* inode = d_inode(path->dentry);
    generic_fillattr(idmap, request_mask, inode, stat);
    return 0;
}

static const struct inode_operations testvfs_dir_inode_ops = {
    .lookup = testvfs_lookup,
    .getattr = testvfs_getattr
};


// what are the files in the directory represented by the ctx
// . 
// ..
// test.txt
static int testvfs_iterate(struct file* filp, struct dir_context* ctx)
{
    struct testvfs_sb_info* sbi = testvfs_sb(file_inode(filp)->i_sb);
    if (ctx->pos == 0)
    {
        // ..
        // .
        // files begin here.

        if (!dir_emit_dots(filp, ctx))
        {
            return 0;
        }
    }

    if (ctx->pos <= 2)
    {
        if (!dir_emit(ctx, TESTVFS_FILE_NAME, strlen(TESTVFS_FILE_NAME), 
                sbi->file_inode->i_ino, DT_REG))
        {
            return 0;
        }
        ctx->pos = 3;
    }

    return 0;
}
static const struct file_operations testvfs_dir_ops = {
    .owner = THIS_MODULE,
    .iterate_shared = testvfs_iterate,
    .llseek = default_llseek
};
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

static void testvfs_kill_sb(struct super_block* sb)
{
    struct testvfs_sb_info* sbi = testvfs_sb(sb);
    if (sbi)
    {
        if (sbi->file_inode)
        {
            iput(sbi->file_inode);
        }

        kfree(sbi);
        sb->s_fs_info = NULL;
    }

    kill_anon_super(sb);
}
static struct file_system_type testvfs_type = {
    .owner = THIS_MODULE,
    .name = TESTVFS_NAME,
    .mount = testvfs_mount,
    .kill_sb = testvfs_kill_sb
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

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Daniel McCarthy");
MODULE_DESCRIPTION("Minimal VFS that makes one in memory file.");