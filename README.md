ADVANCED C CLIENT-SERVER CHAT (Windows / MinGW)

Files
-----
common.h / common.c : shared packet protocol and reliable send/receive helpers
server.c            : TCP server; one Windows thread per connected client
client.c            : chat client; separate receiver thread

Build (PowerShell, in this directory)
-------------------------------------
gcc server.c common.c -o server.exe -lws2_32
gcc client.c common.c -o client.exe -lws2_32

Run
---
Terminal 1:
    .\server.exe
or choose a port:
    .\server.exe 5050

Terminal 2:
    .\client.exe
or connect to another IPv4 address:
    .\client.exe 192.168.1.10 5050

Open more terminals and run additional clients.

Protocol
--------
Every packet has a 8-byte header:
    magic   : 32-bit protocol marker
    type    : 16-bit packet type
    length  : 16-bit payload length
All header fields are sent in network byte order. Payload follows the header.

Packet types:
    1 JOIN, 2 CHAT, 3 NOTICE, 4 ERROR, 5 LEAVE

Notes
-----
- This is an educational TCP chat example, not production-ready software.
- It uses a simple custom packet format, not encryption or TLS.
- The server accepts IPv4 clients and supports up to 64 concurrent clients.
- The server binds to all network interfaces. Use only on a trusted network
  unless you add authentication, TLS, rate limits, and stronger validation.
- Windows Firewall may ask whether to allow server.exe.
- Ctrl+C stops the server.
