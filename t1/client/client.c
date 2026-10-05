/*
authors:
Arthur Marraui (24100604)
Caetano Borba Peruzzo (24102642)
Joao Pedro Darabas Cardoso (24204069)
*/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <netdb.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "protocol.h"

#define ADDR_SIZE 256

int resolve(const char *server_arg, struct sockaddr_in *addr)
{
    char host[ADDR_SIZE];
    char port[16];
    char *colon;
    struct addrinfo hints;
    struct addrinfo *res;

    strncpy(host, server_arg, ADDR_SIZE - 1);
    host[ADDR_SIZE - 1] = '\0';
    colon = strchr(host, ':');
    if (colon != NULL) {
        *colon = '\0';
        snprintf(port, sizeof(port), "%s", colon + 1);
    } else {
        snprintf(port, sizeof(port), "%d", DEFAULT_PORT);
    }

    memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host, port, &hints, &res) != 0)
        return -1;
    memcpy(addr, res->ai_addr, sizeof(*addr));
    freeaddrinfo(res);
    return 0;
}

int request_send(int sock, struct sockaddr_in *server, struct request_send *req, uint32_t *offset)
{
    char buf[BUF_SIZE];
    struct send_acc acc;
    struct error_packet err;
    struct sockaddr_in from;

    for (int i = 0; i < MAX_RETRIES; i++) {
        sendto(sock, req, sizeof(*req), 0, (struct sockaddr *)server, sizeof(*server));
        socklen_t from_len = sizeof(from);
        ssize_t n = recvfrom(sock, buf, sizeof(buf), 0, (struct sockaddr *)&from, &from_len);
        if (n <= 0)
            continue;
        if (from.sin_addr.s_addr != server->sin_addr.s_addr)
            continue;
        if (buf[0] == PKT_SEND_ACC && n >= (ssize_t)sizeof(acc)) {
            memcpy(&acc, buf, sizeof(acc));
            *offset = ntohl(acc.offset);
            // to witch port comunicate with from now on
            *server = from;
            return 0;
        }
        if (buf[0] == PKT_ERROR && n >= (ssize_t)sizeof(err)) {
            memcpy(&err, buf, sizeof(err));
            err.msg[MSG_SIZE - 1] = '\0';
            fprintf(stderr, "server error: %s\n", err.msg);
            return -1;
        }
    }
    fprintf(stderr, "no response from server\n");
    return -1;
}

int wait_ack(int sock, struct sockaddr_in *server, uint8_t* seq)
{
    char buf[BUF_SIZE];
    struct ack_packet ack;
    struct error_packet err;
    struct sockaddr_in from;

    while (1) {
        socklen_t from_len = sizeof(from);
        ssize_t n = recvfrom(sock, buf, sizeof(buf), 0, (struct sockaddr *)&from, &from_len);
        if (n < 0)
            return 0;
        if (!same_addr(&from, server))
            continue;
        if (buf[0] == PKT_ERROR && n >= (ssize_t)sizeof(err)) {
            memcpy(&err, buf, sizeof(err));
            err.msg[MSG_SIZE - 1] = '\0';
            fprintf(stderr, "\nserver error: %s\n", err.msg);
            return -1;
        }
        if (n < (ssize_t)sizeof(ack) || buf[0] != PKT_ACK)
            continue;
        memcpy(&ack, buf, sizeof(ack));
        if (ack.seq == (uint8_t)(*seq + 1)) {
            *seq = ack.seq;
            return 1;
        }
    }
}

int transfer(int sock, struct sockaddr_in *server, FILE *f, uint32_t sent, uint32_t total)
{
    struct data_packet data;
    uint8_t seq = 0;
    size_t len;
    int acked;
    int i;

    while (sent < total) {
        memset(&data, 0, sizeof(data));
        len = fread(data.data, 1, DATA_SIZE, f);
        if (len == 0) {
            fprintf(stderr, "\nerror reading file\n");
            return -1;
        }
        data.type = PKT_DATA;
        data.seq = seq;
        data.size = htons(len);

        acked = 0;
        for (i = 0; i < MAX_RETRIES && acked == 0; i++) {
            sendto(sock, &data, sizeof(data), 0, (struct sockaddr *)server, sizeof(*server));
            acked = wait_ack(sock, server, &seq);
        }
        if (acked < 0)
            return -1;
        if (acked == 0) {
            fprintf(stderr, "\nno response from server, giving up\n");
            return -1;
        }

        sent += len;
        printf("\r%u / %u bytes", sent, total);
        fflush(stdout);
    }
    printf("\ndone\n");
    return 0;
}

int send_file(const char *server_arg, const char *file_path)
{
    struct sockaddr_in server_addr;
    struct stat st;

    if (resolve(server_arg, &server_addr) < 0) {
        fprintf(stderr, "invalid server address: %s\n", server_arg);
        return 1;
    }
    if (stat(file_path, &st) < 0 || !S_ISREG(st.st_mode)) {
        fprintf(stderr, "not a regular file: %s\n", file_path);
        return 1;
    }
    if (st.st_size > UINT32_MAX) {
        fprintf(stderr, "file too big (max 4GB)\n");
        return 1;
    }
    if (strlen(file_path) >= PATH_SIZE) {
        fprintf(stderr, "path too long (max %d characters)\n", PATH_SIZE - 1);
        return 1;
    }
    FILE* f = fopen(file_path, "rb");
    if (f == NULL) {
        perror(file_path);
        return 1;
    }

    struct request_send req_send_pkt;

    memset(&req_send_pkt, 0, sizeof(req_send_pkt));
    req_send_pkt.type = PKT_REQUEST_SEND;
    strncpy(req_send_pkt.path, file_path, PATH_SIZE - 1);
    req_send_pkt.size = htonl((uint32_t)st.st_size);

    int sockfd = socket(AF_INET, SOCK_DGRAM, 0);
    set_timeout(sockfd, TIMEOUT_SEC);

    uint32_t offset;

    int result = request_send(sockfd, &server_addr, &req_send_pkt, &offset);

    if (result == 0 && offset > (uint32_t)st.st_size) {
        fprintf(stderr, "server sent an invalid offset\n");
        result = -1;
    }
    if (result == 0 && offset > 0) {
        printf("resuming from byte %u\n", offset);
        fseek(f, offset, 0);
    }
    if (result == 0)
        result = transfer(sockfd, &server_addr, f, offset, (uint32_t)st.st_size);

    close(sockfd);
    fclose(f);
    return result == 0 ? 0 : 1;
}

int main(int argc, char *argv[])
{
    if (argc != 3) {
        printf("usage: %s <server-ip[:port]> <file-path>   (default port %d)\n", argv[0], DEFAULT_PORT);
        return 1;
    }
    return send_file(argv[1], argv[2]);
}
