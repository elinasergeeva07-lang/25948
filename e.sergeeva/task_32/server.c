#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <aio.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "./socket"
#define MAX_CLIENTS 10

struct client {
    int fd;
    struct aiocb cb;
    char byte;
    int active;
    int id;
};

static struct client clients[MAX_CLIENTS];
static volatile sig_atomic_t keep_running = 1;

void sigint_handler(int sig) {
    keep_running = 0;
}

void arm_read(struct client *c) {
    memset(&c->cb, 0, sizeof(struct aiocb));
    c->cb.aio_fildes = c->fd;
    c->cb.aio_buf = &c->byte;
    c->cb.aio_nbytes = 1;
    c->cb.aio_offset = 0;
    c->cb.aio_sigevent.sigev_notify = SIGEV_NONE;

    if (aio_read(&c->cb) == -1) {
        if (errno != EAGAIN && errno != EINPROGRESS) {
            perror("aio_read");
        }
    }
}

int main(void) {
    struct sigaction sa;
    sa.sa_handler = sigint_handler;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0;
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    for (int i = 0; i < MAX_CLIENTS; i++) {
        clients[i].fd = -1;
        clients[i].active = 0;
    }

    unlink(SOCKET_PATH);

    int server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd == -1) {
        perror("socket");
        return 1;
    }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strcpy(addr.sun_path, SOCKET_PATH);

    if (bind(server_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("bind");
        close(server_fd);
        unlink(SOCKET_PATH);
        return 1;
    }

    if (listen(server_fd, 5) == -1) {
        perror("listen");
        close(server_fd);
        unlink(SOCKET_PATH);
        return 1;
    }

    int flags = fcntl(server_fd, F_GETFL, 0);
    fcntl(server_fd, F_SETFL, flags | O_NONBLOCK);

    printf("[СЕРВЕР] AIO-сервер запущен на %s\n", SOCKET_PATH);
    printf("[СЕРВЕР] Ctrl+C для остановки.\n");

    int client_count = 0;
    int next_id = 1;

    while (keep_running) {
        int client_fd;
        while ((client_fd = accept(server_fd, NULL, NULL)) >= 0) {
            int slot = -1;
            for (int i = 0; i < MAX_CLIENTS; i++) {
                if (clients[i].fd == -1) {
                    slot = i;
                    break;
                }
            }

            if (slot == -1) {
                printf("[СЕРВЕР] Лимит клиентов. Отклоняю подключение.\n");
                close(client_fd);
                continue;
            }

            int cflags = fcntl(client_fd, F_GETFL, 0);
            fcntl(client_fd, F_SETFL, cflags & ~O_NONBLOCK);

            clients[slot].fd = client_fd;
            clients[slot].active = 1;
            clients[slot].id = next_id++;
            client_count++;
            printf("[СЕРВЕР] Клиент %d подключён (slot=%d fd=%d). Всего: %d\n",
                   clients[slot].id, slot, client_fd, client_count);

            arm_read(&clients[slot]);
        }

        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (!clients[i].active) continue;

            int err = aio_error(&clients[i].cb);
            if (err == EINPROGRESS || err == EAGAIN) {
                continue;
            }

            if (err != 0 && err != ECANCELED) {
                printf("[СЕРВЕР] Ошибка AIO на клиенте %d: %s\n",
                       clients[i].id, strerror(err));
                close(clients[i].fd);
                clients[i].fd = -1;
                clients[i].active = 0;
                client_count--;
                printf("[СЕРВЕР] Клиент %d отключился (ошибка). Осталось: %d\n",
                       clients[i].id, client_count);
                continue;
            }

            ssize_t ret = aio_return(&clients[i].cb);
            if (ret > 0) {
                char upper = (char)toupper((unsigned char)clients[i].byte);
                write(STDOUT_FILENO, &upper, 1);
                arm_read(&clients[i]);
            } else if (ret == 0) {
                printf("\n[СЕРВЕР] Клиент %d отключился (EOF). Осталось: %d\n",
                       clients[i].id, client_count - 1);
                close(clients[i].fd);
                clients[i].fd = -1;
                clients[i].active = 0;
                client_count--;
            } else {
                printf("[СЕРВЕР] Клиент %d: ошибка чтения\n", clients[i].id);
                close(clients[i].fd);
                clients[i].fd = -1;
                clients[i].active = 0;
                client_count--;
            }
        }

        usleep(10000);
    }

    printf("\n[СЕРВЕР] Остановка...\n");
    for (int i = 0; i < MAX_CLIENTS; i++) {
        if (clients[i].active) {
            aio_cancel(clients[i].fd, &clients[i].cb);
            close(clients[i].fd);
        }
    }
    close(server_fd);
    unlink(SOCKET_PATH);
    printf("[СЕРВЕР] Завершение работы.\n");
    return 0;
}
