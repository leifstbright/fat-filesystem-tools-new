CC = gcc
CFLAGS = -Wall -Wextra -std=c11
TARGETS = diskinfo disklist diskget diskput

all: $(TARGETS)

diskinfo: diskinfo.c
	$(CC) $(CFLAGS) -o $@ diskinfo.c

disklist: disklist.c
	$(CC) $(CFLAGS) -o $@ disklist.c

diskget: diskget.c
	$(CC) $(CFLAGS) -o $@ diskget.c

diskput: diskput.c
	$(CC) $(CFLAGS) -o $@ diskput.c

clean:
	rm -f $(TARGETS) *.o

.PHONY: all clean
