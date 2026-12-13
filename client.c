#include "common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    SOCKET socket;
    volatile LONG running;
} ReceiverContext;

static DWORD WINAPI receiver_worker(LPVOID parameter)
{
    ReceiverContext *context = (ReceiverContext *)parameter;
    char message[MAX_MESSAGE + 1];
    uint16_t type, length;

    while (InterlockedCompareExchange(&context->running, 1, 1)) {
        if (!recv_packet(context->socket, &type, message, MAX_MESSAGE, &length))
            break;

        message[length] = '\0';
        if (type == PKT_ERROR) {
            printf("\n[SERVER ERROR] %s\n", message);
            break;
        } else if (type == PKT_NOTICE) {
            printf("\n[NOTICE] %s\n", message);
        } else if (type == PKT_CHAT) {
            printf("\n%s\n", message);
        }
        printf("> ");
        fflush(stdout);
    }

    InterlockedExchange(&context->running, 0);
    return 0;
}

int main(int argc, char **argv)
{
    WSADATA wsa;
    SOCKET connection;
    struct sockaddr_in server;
    const char *host = (argc > 1) ? argv[1] : "127.0.0.1";
    unsigned short port = DEFAULT_PORT;
    char name[MAX_NAME + 1];
    char input[MAX_MESSAGE + 1];
    ReceiverContext context;
    HANDLE receiver;

    if (argc > 2 && !parse_port(argv[2], &port)) {
        fprintf(stderr, "Usage: %s [server-ip] [port]\n", argv[0]);
        return 1;
    }

    printf("Enter a username (1-%d characters): ", MAX_NAME);
    if (!fgets(name, sizeof(name), stdin)) return 1;
    name[strcspn(name, "\r\n")] = '\0';
    if (!name[0]) {
        fprintf(stderr, "Username cannot be empty.\n");
        return 1;
    }

    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "WSAStartup failed.\n");
        return 1;
    }

    connection = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (connection == INVALID_SOCKET) {
        fprintf(stderr, "socket failed: %d\n", WSAGetLastError());
        WSACleanup();
        return 1;
    }

    memset(&server, 0, sizeof(server));
    server.sin_family = AF_INET;
    server.sin_port = htons(port);

    if (InetPtonA(AF_INET, host, &server.sin_addr) != 1) {
        fprintf(stderr, "Invalid IPv4 address: %s\n", host);
        closesocket(connection);
        WSACleanup();
        return 1;
    }

    if (connect(connection, (struct sockaddr *)&server, sizeof(server)) == SOCKET_ERROR) {
        fprintf(stderr, "Connection failed: %d\n", WSAGetLastError());
        closesocket(connection);
        WSACleanup();
        return 1;
    }

    if (!send_packet(connection, PKT_JOIN, name, (uint16_t)strlen(name))) {
        fprintf(stderr, "Could not send username.\n");
        closesocket(connection);
        WSACleanup();
        return 1;
    }

    context.socket = connection;
    context.running = 1;
    receiver = CreateThread(NULL, 0, receiver_worker, &context, 0, NULL);
    if (!receiver) {
        fprintf(stderr, "Could not create receiver thread.\n");
        closesocket(connection);
        WSACleanup();
        return 1;
    }

    printf("Connected. Enter messages; use /quit to exit.\n");
    while (InterlockedCompareExchange(&context.running, 1, 1)) {
        printf("> ");
        fflush(stdout);

        if (!fgets(input, sizeof(input), stdin)) break;
        input[strcspn(input, "\r\n")] = '\0';

        if (strcmp(input, "/quit") == 0) {
            send_packet(connection, PKT_LEAVE, "", 0);
            break;
        }

        if (input[0] && !send_packet(connection, PKT_CHAT, input,
                                     (uint16_t)strlen(input))) {
            fprintf(stderr, "Send failed.\n");
            break;
        }
    }

    shutdown(connection, SD_BOTH);
    WaitForSingleObject(receiver, 3000);
    CloseHandle(receiver);
    closesocket(connection);
    WSACleanup();
    return 0;
}
