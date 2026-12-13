#include "common.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>

int send_all(SOCKET s, const char *buffer, int length)
{
    int sent = 0;
    while (sent < length) {
        int n = send(s, buffer + sent, length - sent, 0);
        if (n == SOCKET_ERROR || n == 0) return 0;
        sent += n;
    }
    return 1;
}

int recv_all(SOCKET s, char *buffer, int length)
{
    int received = 0;
    while (received < length) {
        int n = recv(s, buffer + received, length - received, 0);
        if (n <= 0) return 0;
        received += n;
    }
    return 1;
}

int send_packet(SOCKET s, uint16_t type, const char *data, uint16_t length)
{
    PacketHeader header;
    header.magic = htonl(PACKET_MAGIC);
    header.type = htons(type);
    header.length = htons(length);

    if (!send_all(s, (const char *)&header, (int)sizeof(header))) return 0;
    if (length && !send_all(s, data, (int)length)) return 0;
    return 1;
}

int recv_packet(SOCKET s, uint16_t *type, char *data, uint16_t capacity,
                uint16_t *received_length)
{
    PacketHeader header;
    uint32_t magic;
    uint16_t length;

    if (!recv_all(s, (char *)&header, (int)sizeof(header))) return 0;

    magic = ntohl(header.magic);
    *type = ntohs(header.type);
    length = ntohs(header.length);

    if (magic != PACKET_MAGIC || length > capacity) return 0;
    if (length && !recv_all(s, data, (int)length)) return 0;

    if (received_length) *received_length = length;
    return 1;
}

int parse_port(const char *text, unsigned short *port)
{
    char *end = NULL;
    unsigned long value;

    if (!text || !*text) return 0;
    value = strtoul(text, &end, 10);
    if (*end != '\0' || value == 0 || value > 65535) return 0;

    *port = (unsigned short)value;
    return 1;
}
