/*
authors:
Arthur Marraui (24100604)
Caetano Borba Peruzzo (24102642)
Joao Pedro Darabas Cardoso (24204069)
*/

#include <sys/socket.h>
#include <sys/time.h>
#include "protocol.h"

void set_timeout(int sock, int seconds)
{
    struct timeval tv;
    tv.tv_sec = seconds;
    tv.tv_usec = 0;
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
}

int same_addr(struct sockaddr_in *a, struct sockaddr_in *b)
{
    return a->sin_addr.s_addr == b->sin_addr.s_addr && a->sin_port == b->sin_port;
}
