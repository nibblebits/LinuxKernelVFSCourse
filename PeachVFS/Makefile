obj-m += peachvfs_mod.o
peachvfs_mod-y := peachvfs.o disk_ptr.o

all:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) modules

clean:
	make -C /lib/modules/$(shell uname -r)/build M=$(PWD) clean