#ifndef _WINSOCK2_H
#define _WINSOCK2_H

#include <stdint.h>
#include <stddef.h>

typedef uintptr_t SOCKET;
typedef unsigned long u_long;
typedef unsigned short u_short;

#define INVALID_SOCKET  ((SOCKET)(~0))
#define SOCKET_ERROR    (-1)

#define AF_INET         2
#define SOCK_STREAM     1
#define SOCK_DGRAM      2
#define IPPROTO_TCP     6
#define SOL_SOCKET      0xFFFF
#define SO_REUSEADDR    0x0004
#define SO_BROADCAST    0x0020
#define SO_SNDBUF       0x1001
#define SO_RCVBUF       0x1002
#define TCP_NODELAY     0x0001
#define INADDR_ANY      0x00000000U
#define INADDR_LOOPBACK 0x7F000001U
#define INADDR_BROADCAST 0xFFFFFFFFU
#define MAKEWORD(a, b)  ((uint16_t)(((uint8_t)((a) & 0xff)) | (((uint16_t)((uint8_t)((b) & 0xff))) << 8)))
#define FIONBIO         0x8004667EU
#define WSAEWOULDBLOCK  10035

struct in_addr {
    uint32_t s_addr;
};

struct sockaddr {
    uint16_t sa_family;
    char     sa_data[14];
};

struct sockaddr_in {
    int16_t        sin_family;
    uint16_t       sin_port;
    struct in_addr sin_addr;
    char           sin_zero[8];
};

struct hostent {
    char   *h_name;
    char  **h_aliases;
    int16_t h_addrtype;
    int16_t h_length;
    char  **h_addr_list;
};

typedef struct WSAData {
    uint16_t wVersion;
    uint16_t wHighVersion;
    char     szDescription[257];
    char     szSystemStatus[129];
    uint16_t iMaxSockets;
    uint16_t iMaxUdpDg;
    char    *lpVendorInfo;
} WSADATA;

int      WSAStartup(uint16_t wVersionRequested, WSADATA *lpWSAData);
int      WSACleanup(void);
int      WSAGetLastError(void);
SOCKET   socket(int af, int type, int protocol);
int      closesocket(SOCKET s);
int      bind(SOCKET s, const struct sockaddr *name, int namelen);
int      listen(SOCKET s, int backlog);
SOCKET   accept(SOCKET s, struct sockaddr *addr, int *addrlen);
int      connect(SOCKET s, const struct sockaddr *name, int namelen);
int      send(SOCKET s, const char *buf, int len, int flags);
int      recv(SOCKET s, char *buf, int len, int flags);
int      sendto(SOCKET s, const char *buf, int len, int flags, const struct sockaddr *to, int tolen);
int      recvfrom(SOCKET s, char *buf, int len, int flags, struct sockaddr *from, int *fromlen);
int      setsockopt(SOCKET s, int level, int optname, const char *optval, int optlen);
int      ioctlsocket(SOCKET s, long cmd, u_long *argp);
int      shutdown(SOCKET s, int how);
struct hostent *gethostbyname(const char *name);
uint32_t htonl(uint32_t hostlong);
uint16_t htons(uint16_t hostshort);
uint32_t ntohl(uint32_t netlong);
uint16_t ntohs(uint16_t netshort);

#endif /* _WINSOCK2_H */
