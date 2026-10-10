all:
	gcc ./lib/peachvfs.c -o ./build/lib/peachvfs.o -c -g
	gcc -g main.c ./build/lib/peachvfs.o -o ./makevfs

clean:
	rm ./build/lib/peachvfs.o
	rm ./makevfs