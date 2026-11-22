#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <poll.h>

#define SOCKET_PATH "./socket"
#define MAX_CLIENTS 10
#define BUF_SIZE 256

volatile sig_atomic_t running = 1;

void sigint_handler(int sig) {
    running = 0;
}

int main(void) {
    signal(SIGINT, sigint_handler);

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

    printf("[СЕРВЕР] Запущен. Ожидание подключений на %s...\n", SOCKET_PATH);
    printf("[СЕРВЕР] Нажмите Ctrl+C для остановки.\n");

    struct pollfd fds[MAX_CLIENTS + 1];
    fds[0].fd = server_fd;
    fds[0].events = POLLIN;

    for (int i = 1; i <= MAX_CLIENTS; i++) {
        fds[i].fd = -1;
    }

    int nfds = 1;
    int client_count = 0;
    char buffer[BUF_SIZE];

    while (running) {
        int ret = poll(fds, nfds, 1000);

        if (ret == -1) {
            if (errno == EINTR) continue;
            perror("poll");
            break;
        }

        if (ret == 0) continue;

        for (int i = 0; i < nfds; i++) {
            if (fds[i].fd == -1) continue;

            if (fds[i].revents & POLLIN) {
                if (fds[i].fd == server_fd) {
                    int client_fd = accept(server_fd, NULL, NULL);
                    if (client_fd == -1) {
                        perror("accept");
                        continue;
                    }

                    int slot = -1;
                    for (int j = 1; j <= MAX_CLIENTS; j++) {
                        if (fds[j].fd == -1) {
                            slot = j;
                            break;
                        }
                    }

                    if (slot == -1) {
                        printf("[СЕРВЕР] Достигнут лимит клиентов. Отклоняю подключение.\n");
                        close(client_fd);
                        continue;
                    }

                    fds[slot].fd = client_fd;
                    fds[slot].events = POLLIN;
                    if (slot >= nfds) nfds = slot + 1;
                    client_count++;
                    printf("[СЕРВЕР] Новый клиент подключен (fd=%d). Всего: %d\n", client_fd, client_count);
                } else {
                    ssize_t bytes_read = read(fds[i].fd, buffer, sizeof(buffer) - 1);
                    if (bytes_read > 0) {
                        buffer[bytes_read] = '\0';
                        for (ssize_t j = 0; j < bytes_read; j++) {
                            buffer[j] = (char)toupper((unsigned char)buffer[j]);
                        }
                        printf("[Клиент %d]: %s", fds[i].fd, buffer);
                    } else {
                        printf("[СЕРВЕР] Клиент %d отключился.\n", fds[i].fd);
                        close(fds[i].fd);
                        fds[i].fd = -1;
                        client_count--;
                        printf("[СЕРВЕР] Осталось клиентов: %d\n", client_count);

                        if (i == nfds - 1) {
                            while (nfds > 1 && fds[nfds - 1].fd == -1) {
                                nfds--;
                            }
                        }
                    }
                }
            }
        }
    }

    printf("\n[СЕРВЕР] Остановка...\n");
    for (int i = 0; i < nfds; i++) {
        if (fds[i].fd != -1) {
            close(fds[i].fd);
        }
    }
    unlink(SOCKET_PATH);
    printf("[СЕРВЕР] Завершение работы.\n");
    return 0;
}
