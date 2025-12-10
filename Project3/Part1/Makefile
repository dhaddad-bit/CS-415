CC = gcc
CFLAGS = -Wall -g -pthread

all: park

park: park.c
	$(CC) $(CFLAGS) -o park park.c

clean:
	rm -f park *.o log*.txt
