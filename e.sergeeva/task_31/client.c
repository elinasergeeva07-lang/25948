#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>

#define SOCKET_PATH "./socket"

int main(int argc, char *argv[]) {
    const char *client_name = argc > 1 ? argv[1] : "CLIENT";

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

    printf("[CLIENT_%s] Подключено к серверу.\n", client_name);

    const char *messages[] = {
        "Hello from client!\n",
        "This is a test message.\n"
    };

    for (int i = 0; i < 3; i++) {
        char buf[256];
        snprintf(buf, sizeof(buf), "[%s] %s", client_name, messages[i]);
        write(sock_fd, buf, strlen(buf));
        usleep(5000000);
    }

    printf("[CLIENT_%s] Все сообщения отправлены. Закрытие соединения...\n", client_name);
    close(sock_fd);
    return 0;
}
