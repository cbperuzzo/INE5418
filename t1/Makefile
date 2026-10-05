CC = gcc
CFLAGS = -Wall -Wextra -pthread -Icommon

all: client/client server/server

client/client: client/client.c common/protocol.c common/protocol.h
	$(CC) $(CFLAGS) -o $@ client/client.c common/protocol.c

server/server: server/server.c common/protocol.c common/protocol.h
	$(CC) $(CFLAGS) -o $@ server/server.c common/protocol.c

clean:
	rm -f client/client server/server

.PHONY: all clean
