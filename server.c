#include "common.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    SOCKET socket;
    char name[MAX_NAME + 1];
    int active;
} Client;

static Client clients[MAX_CLIENTS];
static CRITICAL_SECTION clients_lock;

static void log_line(const char *tag, const char *message)
{
    SYSTEMTIME now;
    GetLocalTime(&now);
    printf("[%02u:%02u:%02u] %-7s %s\n",
           now.wHour, now.wMinute, now.wSecond, tag, message);
    fflush(stdout);
}

static int name_is_used(const char *name)
{
    int i, found = 0;
    for (i = 0; i < MAX_CLIENTS; ++i) {
        if (clients[i].active && _stricmp(clients[i].name, name) == 0) {
            found = 1;
            break;
        }
    }
    return found;
}

static void broadcast_packet(uint16_t type, const char *message, int except_index)
{
    int i;
    EnterCriticalSection(&clients_lock);
    for (i = 0; i < MAX_CLIENTS; ++i) {
        if (clients[i].active && i != except_index) {
            if (!send_packet(clients[i].socket, type, message,
                             (uint16_t)strlen(message))) {
                shutdown(clients[i].socket, SD_BOTH);
            }
        }
    }
    LeaveCriticalSection(&clients_lock);
}

static DWORD WINAPI client_worker(LPVOID parameter)
{
    int index = (int)(INT_PTR)parameter;
    SOCKET client_socket = clients[index].socket;
    char payload[MAX_MESSAGE + 1];
    uint16_t type, length;
    char announcement[MAX_MESSAGE + 1];

    if (!recv_packet(client_socket, &type, payload, MAX_NAME, &length) ||
        type != PKT_JOIN || length == 0) {
        goto cleanup;
    }

    payload[length] = '\0';
    if (strpbrk(payload, "\r\n") != NULL) goto cleanup;

    EnterCriticalSection(&clients_lock);
    if (name_is_used(payload)) {
        LeaveCriticalSection(&clients_lock);
        send_packet(client_socket, PKT_ERROR, "Name already in use", 19);
        goto cleanup;
    }
    strncpy(clients[index].name, payload, MAX_NAME);
    clients[index].name[MAX_NAME] = '\0';
    LeaveCriticalSection(&clients_lock);

    snprintf(announcement, sizeof(announcement), "%s joined the room.",
             clients[index].name);
    log_line("JOIN", announcement);
    broadcast_packet(PKT_NOTICE, announcement, index);
    send_packet(client_socket, PKT_NOTICE, "Connected. Type /quit to leave.", 30);

    while (recv_packet(client_socket, &type, payload, MAX_MESSAGE, &length)) {
        payload[length] = '\0';

        if (type == PKT_LEAVE ||
            (type == PKT_CHAT && strcmp(payload, "/quit") == 0)) {
            break;
        }

        if (type != PKT_CHAT || length == 0) continue;

        {
            char outgoing[MAX_MESSAGE + MAX_NAME + 8];
            snprintf(outgoing, sizeof(outgoing), "%s: %s",
                     clients[index].name, payload);
            log_line("CHAT", outgoing);
            broadcast_packet(PKT_CHAT, outgoing, -1);
        }
    }

cleanup:
    EnterCriticalSection(&clients_lock);
    if (clients[index].active) {
        char old_name[MAX_NAME + 1];
        strncpy(old_name, clients[index].name, MAX_NAME);
        old_name[MAX_NAME] = '\0';
        clients[index].active = 0;
        clients[index].name[0] = '\0';
        closesocket(clients[index].socket);
        LeaveCriticalSection(&clients_lock);

        if (old_name[0]) {
            snprintf(announcement, sizeof(announcement), "%s left the room.", old_name);
            log_line("LEAVE", announcement);
            broadcast_packet(PKT_NOTICE, announcement, -1);
        }
    } else {
        LeaveCriticalSection(&clients_lock);
    }
    return 0;
}

int main(int argc, char **argv)
{
    WSADATA wsa;
    SOCKET listener;
    struct sockaddr_in address;
    unsigned short port = DEFAULT_PORT;
    int i, opt = 1;

    if (argc > 1 && !parse_port(argv[1], &port)) {
        fprintf(stderr, "Usage: %s [port]\n", argv[0]);
        return 1;
    }

    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        fprintf(stderr, "WSAStartup failed.\n");
        return 1;
    }

    InitializeCriticalSection(&clients_lock);
    for (i = 0; i < MAX_CLIENTS; ++i) {
        clients[i].active = 0;
        clients[i].socket = INVALID_SOCKET;
        clients[i].name[0] = '\0';
    }

    listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listener == INVALID_SOCKET) {
        fprintf(stderr, "socket failed: %d\n", WSAGetLastError());
        goto shutdown_server;
    }

    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, (const char *)&opt, sizeof(opt));
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_ANY);
    address.sin_port = htons(port);

    if (bind(listener, (struct sockaddr *)&address, sizeof(address)) == SOCKET_ERROR ||
        listen(listener, SOMAXCONN) == SOCKET_ERROR) {
        fprintf(stderr, "bind/listen failed: %d\n", WSAGetLastError());
        closesocket(listener);
        goto shutdown_server;
    }

    printf("Chat server listening on port %u. Press Ctrl+C to stop.\n", port);

    for (;;) {
        SOCKET incoming = accept(listener, NULL, NULL);
        int slot = -1;

        if (incoming == INVALID_SOCKET) {
            fprintf(stderr, "accept failed: %d\n", WSAGetLastError());
            continue;
        }

        EnterCriticalSection(&clients_lock);
        for (i = 0; i < MAX_CLIENTS; ++i) {
            if (!clients[i].active) {
                slot = i;
                clients[i].socket = incoming;
                clients[i].active = 1;
                clients[i].name[0] = '\0';
                break;
            }
        }
        LeaveCriticalSection(&clients_lock);

        if (slot < 0) {
            send_packet(incoming, PKT_ERROR, "Server is full", 14);
            closesocket(incoming);
            continue;
        }

        {
            HANDLE thread = CreateThread(NULL, 0, client_worker,
                                         (LPVOID)(INT_PTR)slot, 0, NULL);
            if (!thread) {
                EnterCriticalSection(&clients_lock);
                clients[slot].active = 0;
                closesocket(incoming);
                LeaveCriticalSection(&clients_lock);
            } else {
                CloseHandle(thread);
            }
        }
    }

    closesocket(listener);

shutdown_server:
    DeleteCriticalSection(&clients_lock);
    WSACleanup();
    return 1;
}
