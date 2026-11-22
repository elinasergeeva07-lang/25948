#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "./socket"

int main(int argc, char *argv[]) {
    signal(SIGPIPE, SIG_IGN);

    const char *name = argc > 1 ? argv[1] : "CLIENT";

    int sock_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (sock_fd == -1) {
        perror("socket");
        return 1;
    }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    strcpy(addr.sun_path, SOCKET_PATH);

    if (connect(sock_fd, (struct sockaddr *)&addr, sizeof(addr)) == -1) {
        perror("connect");
        close(sock_fd);
        return 1;
    }

    printf("[%s] Подключено к серверу.\n", name);

    const char *messages[] = {
        "hello from client\n",
        "this is a test message\n",
        "asynchronous io is awesome\n"
    };

    for (int i = 0; i < 3; i++) {
        char buf[256];
        snprintf(buf, sizeof(buf), "[%s] %s", name, messages[i]);

        for (size_t j = 0; j < strlen(buf); j++) {
            buf[j] = (char)toupper((unsigned char)buf[j]);
        }

        write(sock_fd, buf, strlen(buf));
        usleep(6000000);
    }

    printf("[%s] Все сообщения отправлены. Закрытие соединения...\n", name);
    close(sock_fd);
    return 0;
}
