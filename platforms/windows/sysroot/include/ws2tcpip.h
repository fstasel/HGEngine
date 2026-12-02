#ifndef _WS2TCPIP_H
#define _WS2TCPIP_H

#include <winsock2.h>

typedef int socklen_t;

int         inet_pton(int af, const char *src, void *dst);
const char *inet_ntop(int af, const void *src, char *dst, size_t size);

#endif /* _WS2TCPIP_H */
