/*
authors:
Arthur Marraui (24100604)
Caetano Borba Peruzzo (24102642)
Joao Pedro Darabas Cardoso (24204069)
*/

#ifndef PROTOCOL_H
#define PROTOCOL_H

#include <stdint.h>
#include <netinet/in.h>

#define DATA_SIZE 1024
#define PATH_SIZE 256
#define MSG_SIZE 128
#define BUF_SIZE 2048
#define TIMEOUT_SEC 1
#define MAX_RETRIES 5
#define DEFAULT_PORT 9000

#define PKT_REQUEST_SEND 1
#define PKT_SEND_ACC 2
#define PKT_DATA 3
#define PKT_ACK 4
#define PKT_ERROR 5

struct request_send {
    uint8_t type;
    char path[PATH_SIZE];
    uint32_t size;
};

struct send_acc {
    uint8_t type;
    uint32_t offset;
};

struct data_packet {
    uint8_t type;
    uint8_t seq;
    uint16_t size;
    char data[DATA_SIZE];
};

struct ack_packet {
    uint8_t type;
    uint8_t seq;
};

struct error_packet {
    uint8_t type;
    char msg[MSG_SIZE];
};

void set_timeout(int sock, int seconds);
int same_addr(struct sockaddr_in *a, struct sockaddr_in *b);

#endif
