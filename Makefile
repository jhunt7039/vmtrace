all: vmtrace short-loop

vmtrace: main.cpp
	g++ -std=c++14 main.cpp -o vmtrace

short-loop: short-loop.asm
	nasm -f elf64 short-loop.asm -o short-loop.o
	ld short-loop.o -o short-loop

clean:
	rm -f vmtrace short-loop short-loop.o
