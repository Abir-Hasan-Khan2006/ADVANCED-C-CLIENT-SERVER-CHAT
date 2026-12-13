#ifndef COMMON_H
#define COMMON_H

#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <stdint.h>

#define DEFAULT_PORT 5050
#define MAX_NAME 24
#define MAX_MESSAGE 1024
#define MAX_CLIENTS 64
#define PACKET_MAGIC 0x43535031u

enum PacketType {
    PKT_JOIN = 1,
    PKT_CHAT = 2,
    PKT_NOTICE = 3,
    PKT_ERROR = 4,
    PKT_LEAVE = 5
};

#pragma pack(push, 1)
typedef struct {
    uint32_t magic;
    uint16_t type;
    uint16_t length;
} PacketHeader;
#pragma pack(pop)

int send_all(SOCKET s, const char *buffer, int length);
int recv_all(SOCKET s, char *buffer, int length);
int send_packet(SOCKET s, uint16_t type, const char *data, uint16_t length);
int recv_packet(SOCKET s, uint16_t *type, char *data, uint16_t capacity,
                uint16_t *received_length);
int parse_port(const char *text, unsigned short *port);

#endif
