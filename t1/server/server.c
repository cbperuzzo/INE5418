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
#include <pthread.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include "protocol.h"

#define IDLE_TIMEOUT_SEC ((MAX_RETRIES + 1) * TIMEOUT_SEC)
#define LINGER_SEC 3
#define MAX_TRANSFERS 64
#define DIR_SIZE 512
#define FILE_PATH_SIZE (DIR_SIZE + PATH_SIZE + 16)

struct transfer {
    struct sockaddr_in client;
    int sock;
    FILE *file;
    FILE *lbt;
    char file_path[FILE_PATH_SIZE];
    char lbt_path[FILE_PATH_SIZE];
    uint32_t size;
    uint32_t offset;
    uint32_t received;
    uint8_t expected;
};

static char files_dir[DIR_SIZE + 8];
static char lbt_dir[DIR_SIZE + 8];
static struct transfer *active[MAX_TRANSFERS];
static pthread_mutex_t active_lock = PTHREAD_MUTEX_INITIALIZER;

int is_dir(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

int clean_path(char *path, char *out, size_t size)
{
    char *save;
    char *part;
    size_t len = 0;

    out[0] = '\0';
    for (part = strtok_r(path, "/", &save); part != NULL; part = strtok_r(NULL, "/", &save)) {
        if (strcmp(part, ".") == 0)
            continue;
        if (strcmp(part, "..") == 0)
            return 0;
        len += snprintf(out + len, size - len, "%s%s", len > 0 ? "/" : "", part);
        if (len >= size)
            return 0;
    }
    return len > 0;
}

void make_dirs(char *path, size_t base_len)
{
    size_t i;
    for (i = base_len + 1; path[i] != '\0'; i++) {
        if (path[i] == '/') {
            path[i] = '\0';
            mkdir(path, 0755);
            path[i] = '/';
        }
    }
}

void send_error(int sock, struct sockaddr_in *addr, const char *msg)
{
    struct error_packet err;
    memset(&err, 0, sizeof(err));
    err.type = PKT_ERROR;
    strncpy(err.msg, msg, MSG_SIZE - 1);
    sendto(sock, &err, sizeof(err), 0, (struct sockaddr *)addr, sizeof(*addr));
}

void send_ack(int sock, struct sockaddr_in *addr, uint8_t seq)
{
    struct ack_packet ack;
    ack.type = PKT_ACK;
    ack.seq = seq;
    sendto(sock, &ack, sizeof(ack), 0, (struct sockaddr *)addr, sizeof(*addr));
}

void send_acc(struct transfer *t)
{
    struct send_acc acc;
    memset(&acc, 0, sizeof(acc));
    acc.type = PKT_SEND_ACC;
    acc.offset = htonl(t->offset);
    sendto(t->sock, &acc, sizeof(acc), 0, (struct sockaddr *)&t->client, sizeof(t->client));
}

uint32_t read_lbt(const char *path)
{
    unsigned int value = 0;
    FILE *f = fopen(path, "r");
    if (f == NULL)
        return 0;
    if (fscanf(f, "%u", &value) != 1)
        value = 0;
    fclose(f);
    return value;
}

void write_lbt(FILE *lbt, uint32_t value)
{
    rewind(lbt);
    fprintf(lbt, "%u\n", value);
    fflush(lbt);
}

int find_active(const char *file_path)
{
    int i;
    for (i = 0; i < MAX_TRANSFERS; i++) {
        if (active[i] != NULL && strcmp(active[i]->file_path, file_path) == 0)
            return i;
    }
    return -1;
}

int free_slot(void)
{
    int i;
    for (i = 0; i < MAX_TRANSFERS; i++) {
        if (active[i] == NULL)
            return i;
    }
    return -1;
}

void unregister(struct transfer *t)
{
    int i;
    pthread_mutex_lock(&active_lock);
    for (i = 0; i < MAX_TRANSFERS; i++) {
        if (active[i] == t)
            active[i] = NULL;
    }
    pthread_mutex_unlock(&active_lock);
}

int receive_file(struct transfer *t)
{
    char buf[BUF_SIZE];
    struct data_packet data;
    struct sockaddr_in from;
    socklen_t from_len;
    ssize_t n;

    set_timeout(t->sock, IDLE_TIMEOUT_SEC);
    while (t->received < t->size) {
        from_len = sizeof(from);
        n = recvfrom(t->sock, buf, sizeof(buf), 0, (struct sockaddr *)&from, &from_len);
        if (n < 0)
            return 0;
        if (!same_addr(&from, &t->client) || n < (ssize_t)sizeof(data) || buf[0] != PKT_DATA)
            continue;

        memcpy(&data, buf, sizeof(data));
        data.size = ntohs(data.size);
        if (data.seq == t->expected && data.size <= DATA_SIZE && t->received + data.size <= t->size) {
            if (fwrite(data.data, 1, data.size, t->file) != data.size || fflush(t->file) != 0) {
                send_error(t->sock, &t->client, "write error on server");
                return 0;
            }
            t->received += data.size;
            write_lbt(t->lbt, t->received);
            t->expected++;
        }
        send_ack(t->sock, &t->client, t->expected);
    }
    return 1;
}

void linger(struct transfer *t)
{
    char buf[BUF_SIZE];
    struct data_packet data;
    struct sockaddr_in from;
    socklen_t from_len;
    ssize_t n;

    set_timeout(t->sock, LINGER_SEC);
    while (1) {
        from_len = sizeof(from);
        n = recvfrom(t->sock, buf, sizeof(buf), 0, (struct sockaddr *)&from, &from_len);
        if (n < 0)
            break;
        if (same_addr(&from, &t->client) && n >= (ssize_t)sizeof(data) && buf[0] == PKT_DATA)
            send_ack(t->sock, &t->client, t->expected);
    }
}

void *handle_transfer(void *arg)
{
    struct transfer *t = arg;
    int complete = receive_file(t);

    fclose(t->file);
    fclose(t->lbt);
    if (complete)
        remove(t->lbt_path);
    unregister(t);

    if (complete) {
        printf("%s complete (%u bytes)\n", t->file_path, t->received);
        linger(t);
    } else {
        printf("%s interrupted at byte %u of %u\n", t->file_path, t->received, t->size);
    }

    close(t->sock);
    free(t);
    return NULL;
}

void open_transfer(int main_sock, struct sockaddr_in *client, const char *rel_path, uint32_t size)
{
    struct transfer *t;
    struct sockaddr_in local;
    pthread_t thread;
    int slot;

    slot = free_slot();
    if (slot < 0) {
        send_error(main_sock, client, "server busy, try again later");
        return;
    }

    t = calloc(1, sizeof(struct transfer));
    t->client = *client;
    t->size = size;
    snprintf(t->file_path, FILE_PATH_SIZE, "%s/%s", files_dir, rel_path);
    snprintf(t->lbt_path, FILE_PATH_SIZE, "%s/%s.lbt", lbt_dir, rel_path);
    make_dirs(t->file_path, strlen(files_dir));
    make_dirs(t->lbt_path, strlen(lbt_dir));

    t->offset = read_lbt(t->lbt_path);
    if (t->offset > size)
        t->offset = 0;

    t->lbt = fopen(t->lbt_path, "w");
    if (t->lbt == NULL) {
        send_error(main_sock, client, "could not create file on server");
        free(t);
        return;
    }

    if (t->offset > 0)
        t->file = fopen(t->file_path, "r+b");
    if (t->file == NULL) {
        t->offset = 0;
        t->file = fopen(t->file_path, "wb");
    }
    write_lbt(t->lbt, t->offset);
    if (t->file == NULL) {
        send_error(main_sock, client, "could not create file on server");
        fclose(t->lbt);
        free(t);
        return;
    }
    ftruncate(fileno(t->file), t->offset);
    fseek(t->file, t->offset, SEEK_SET);
    t->received = t->offset;

    t->sock = socket(AF_INET, SOCK_DGRAM, 0);
    memset(&local, 0, sizeof(local));
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    local.sin_port = 0;
    bind(t->sock, (struct sockaddr *)&local, sizeof(local));

    active[slot] = t;
    printf("%s:%d -> %s (%u bytes, starting at byte %u)\n", inet_ntoa(client->sin_addr),
           ntohs(client->sin_port), t->file_path, size, t->offset);
    send_acc(t);

    if (pthread_create(&thread, NULL, handle_transfer, t) != 0) {
        active[slot] = NULL;
        fclose(t->file);
        fclose(t->lbt);
        close(t->sock);
        free(t);
        return;
    }
    pthread_detach(thread);
}

void start_transfer(int main_sock, struct sockaddr_in *client, struct request_send *req)
{
    char file_path[FILE_PATH_SIZE];
    char rel_path[PATH_SIZE];
    int slot;

    req->path[PATH_SIZE - 1] = '\0';
    if (!clean_path(req->path, rel_path, sizeof(rel_path))) {
        send_error(main_sock, client, "invalid file path");
        return;
    }
    snprintf(file_path, sizeof(file_path), "%s/%s", files_dir, rel_path);

    pthread_mutex_lock(&active_lock);
    slot = find_active(file_path);
    if (slot >= 0 && same_addr(&active[slot]->client, client))
        send_acc(active[slot]);
    else if (slot >= 0)
        send_error(main_sock, client, "file is being transferred by another client, try again in a few seconds");
    else
        open_transfer(main_sock, client, rel_path, ntohl(req->size));
    pthread_mutex_unlock(&active_lock);
}

int main(int argc, char *argv[])
{
    const char *storage_dir = getenv("HOME");
    int port = DEFAULT_PORT;

    char buf[BUF_SIZE];

    if (storage_dir == NULL)
        storage_dir = ".";
    if (argc >= 2)
        port = atoi(argv[1]);
    if (argc >= 3)
        storage_dir = argv[2];
    if (argc > 3 || port <= 0 || port > 65535) {
        printf("usage: %s [port] [directory]   (defaults: %d, $HOME)\n", argv[0], DEFAULT_PORT);
        return 1;
    }
    if (!is_dir(storage_dir) || strlen(storage_dir) >= DIR_SIZE) {
        fprintf(stderr, "invalid directory: %s\n", storage_dir);
        return 1;
    }

    snprintf(files_dir, sizeof(files_dir), "%s/files", storage_dir);
    snprintf(lbt_dir, sizeof(lbt_dir), "%s/lbt", storage_dir);
    mkdir(files_dir, 0755);
    mkdir(lbt_dir, 0755);
    if (!is_dir(files_dir) || !is_dir(lbt_dir)) {
        fprintf(stderr, "could not create %s and %s\n", files_dir, lbt_dir);
        return 1;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);

    int sockfd = socket(AF_INET, SOCK_DGRAM, 0);

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(port);
    if (bind(sockfd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        perror("bind");
        return 1;
    }
    printf("listening on port %d, saving files to %s\n", port, storage_dir);

    struct sockaddr_in client_addr;
    struct request_send req;
    while (1) {
        socklen_t client_len = sizeof(client_addr);
        ssize_t n = recvfrom(sockfd, buf, sizeof(buf), 0, (struct sockaddr *)&client_addr, &client_len);
        if (n < (ssize_t)sizeof(req) || buf[0] != PKT_REQUEST_SEND)
            continue;
        memcpy(&req, buf, sizeof(req));
        start_transfer(sockfd, &client_addr, &req);
    }
    return 0;
}
