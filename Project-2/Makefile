# Compiler and flags
CC = gcc
# the -g for debugging -w -Wall for warnings, -Werror to treat warnings as errors
CFLAGS = -g -w -Wall -Werror

# Targets to build
TARGETS = part1 part2 part3 part4

# Default 'all' target builds all parts
all: $(TARGETS)

# Rule for building part1
part1: part1.c 
		$(CC) $(CFLAGS) -o part1 part1.c

# Rule for building part2
part2: part2.c 
		$(CC) $(CFLAGS) -o part2 part2.c

# Rule for building part3
part3: part3.c 
		$(CC) $(CFLAGS) -o part3 part3.c

# Rule for building part4
part4: part4.c 
		$(CC) $(CFLAGS) -o part4 part4.c

# Cleanup
clean: 
		rm -f $(TARGETS) *.o