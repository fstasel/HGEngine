#include "hg_net.h"
#include "hg_endian.h"
#include "hg_video.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int socklen_t;
#define hg_closesocket(s) closesocket(s)
#else
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#if !defined(HG_PLATFORM_MACOS)
#include <netdb.h>
#endif
#define hg_closesocket(s) close(s)
#endif

static const int k_mp_action_maps[17] = {
    23, 25, 26, 27, 28, 29, 30, 31, 33, 34, 35, 37, 38, 39, 40, 41, 42
};

static bool hg_parse_ipv4(const char *ip, uint32_t *out_net_addr) {
    if (!ip || !out_net_addr) return false;
    uint32_t parts[4] = {0, 0, 0, 0};
    const char *p = ip;
    for (int i = 0; i < 4; i++) {
        if (*p < '0' || *p > '9') return false;
        uint32_t val = 0;
        while (*p >= '0' && *p <= '9') {
            val = val * 10U + (uint32_t)(*p - '0');
            if (val > 255U) return false;
            p++;
        }
        parts[i] = val;
        if (i < 3) {
            if (*p != '.') return false;
            p++;
        }
    }
    if (*p != '\0') return false;
    uint32_t host_u32 = (parts[0] << 24) | (parts[1] << 16) | (parts[2] << 8) | parts[3];
    *out_net_addr = htonl(host_u32);
    return true;
}

static void hg_format_ipv4(uint32_t net_addr, char *out_buf, size_t cap) {
    uint32_t h = ntohl(net_addr);
    snprintf(out_buf, cap, "%u.%u.%u.%u",
             (unsigned)((h >> 24) & 0xFFU),
             (unsigned)((h >> 16) & 0xFFU),
             (unsigned)((h >>  8) & 0xFFU),
             (unsigned)( h        & 0xFFU));
}

#if defined(HG_PLATFORM_MACOS)
#define HG_SOL_SOCKET   0xFFFF
#define HG_SO_REUSEADDR 0x0004
#define HG_SO_REUSEPORT 0x0200
#define HG_SO_BROADCAST 0x0020
#define HG_SO_SNDBUF    0x1001
#define HG_SO_RCVBUF    0x1002
#define HG_O_NONBLOCK   0x0004
#define HG_EAGAIN       35
#define HG_EINTR        4
struct hostent {
    char  *h_name;
    char **h_aliases;
    int    h_addrtype;
    int    h_length;
    char **h_addr_list;
};
extern struct hostent *gethostbyname(const char *name);
typedef struct {
    uint8_t        sin_len;
    uint8_t        sin_family;
    uint16_t       sin_port;
    struct in_addr sin_addr;
    char           sin_zero[8];
} hg_sockaddr_in;
#define HG_INIT_SIN(a) do { memset(&(a), 0, sizeof(a)); (a).sin_len = sizeof(a); (a).sin_family = AF_INET; } while (0)
#else
#define HG_SOL_SOCKET   SOL_SOCKET
#define HG_SO_REUSEADDR SO_REUSEADDR
#ifdef SO_REUSEPORT
#define HG_SO_REUSEPORT SO_REUSEPORT
#endif
#define HG_SO_BROADCAST SO_BROADCAST
#define HG_SO_SNDBUF    SO_SNDBUF
#define HG_SO_RCVBUF    SO_RCVBUF
#if !defined(_WIN32)
#define HG_O_NONBLOCK   O_NONBLOCK
#define HG_EAGAIN       EAGAIN
#define HG_EINTR        EINTR
#endif
typedef struct sockaddr_in hg_sockaddr_in;
#define HG_INIT_SIN(a) do { memset(&(a), 0, sizeof(a)); (a).sin_family = AF_INET; } while (0)
#endif

static bool hg_resolve_host_ipv4(const char *host, uint32_t *out_net_addr) {
    if (!host || !out_net_addr) return false;
    while (*host == ' ' || *host == '\t') host++;
    char clean[128];
    size_t n = 0;
    while (host[n] != '\0' && n + 1 < sizeof(clean)) {
        clean[n] = host[n];
        n++;
    }
    while (n > 0 && (clean[n - 1] == ' ' || clean[n - 1] == '\t' || clean[n - 1] == '\r' || clean[n - 1] == '\n')) {
        n--;
    }
    clean[n] = '\0';
    if (n == 0) return false;
    if (strcmp(clean, "localhost") == 0) {
        *out_net_addr = htonl(0x7F000001U);
        return true;
    }
    if (hg_parse_ipv4(clean, out_net_addr)) {
        return true;
    }
    struct hostent *he = gethostbyname(clean);
    if (he && he->h_addrtype == AF_INET && he->h_length >= 4 && he->h_addr_list && he->h_addr_list[0]) {
        memcpy(out_net_addr, he->h_addr_list[0], 4);
        return true;
    }
    return false;
}

static void set_nonblocking(int fd) {
    if (fd < 0) return;
#if defined(_WIN32)
    u_long mode = 1;
    ioctlsocket(fd, FIONBIO, &mode);
#else
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags >= 0) fcntl(fd, F_SETFL, flags | HG_O_NONBLOCK);
#endif
}

static void set_nodelay(int fd) {
    if (fd < 0) return;
    int one = 1;
    int buf_sz = 1048576;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char *)&one, sizeof(one));
    setsockopt(fd, HG_SOL_SOCKET, HG_SO_SNDBUF, (const char *)&buf_sz, sizeof(buf_sz));
    setsockopt(fd, HG_SOL_SOCKET, HG_SO_RCVBUF, (const char *)&buf_sz, sizeof(buf_sz));
#if defined(HG_PLATFORM_MACOS)
    setsockopt(fd, HG_SOL_SOCKET, 0x1022 /* SO_NOSIGPIPE */, (const char *)&one, sizeof(one));
#endif
}

#if defined(_WIN32) || defined(HG_PLATFORM_MACOS)
#define HG_SEND_FLAGS 0
#elif defined(MSG_NOSIGNAL)
#define HG_SEND_FLAGS MSG_NOSIGNAL
#else
#define HG_SEND_FLAGS 0
#endif

static bool send_all_bytes_fd(int fd, const uint8_t *buf, uint32_t len) {
    uint32_t sent = 0;
    int retries = 0;
    while (sent < len) {
        int n = (int)send(fd, (const char *)(buf + sent), (int)(len - sent), HG_SEND_FLAGS);
        if (n > 0) {
            sent += (uint32_t)n;
            retries = 0;
        } else {
#if defined(_WIN32)
            int err = WSAGetLastError();
            if (err == WSAEWOULDBLOCK && ++retries < 3000) { SDL_Delay(1); continue; }
#else
            if ((errno == HG_EAGAIN || errno == HG_EINTR) && ++retries < 3000) { SDL_Delay(1); continue; }
#endif
            return false;
        }
    }
    return true;
}

static void send_packet_fd(int fd, uint8_t type, const void *payload, uint32_t len) {
    if (fd < 0) return;
    uint8_t hdr[5];
    hdr[0] = type;
    hg_wbe32(hdr + 1, len);
    if (!send_all_bytes_fd(fd, hdr, 5)) {
        shutdown(fd, 2);
        return;
    }
    if (len > 0 && payload) {
        if (!send_all_bytes_fd(fd, (const uint8_t *)payload, len)) {
            shutdown(fd, 2);
            return;
        }
    }
}

/* Fast lossless PackBits / byte-run codec so 134 KB WorldSync snapshots compress to ~4.4 KB on the wire */
static size_t hg_rle_compress(const uint8_t *src, size_t src_len, uint8_t *dst, size_t dst_cap) {
    if (!src || !dst || dst_cap < 4 + src_len + (src_len / 128) + 16) return 0;
    hg_wbe32(dst, (uint32_t)src_len);
    size_t sp = 0, dp = 4;
    while (sp < src_len) {
        size_t run = 1;
        while (sp + run < src_len && run < 130 && src[sp + run] == src[sp]) run++;
        if (run >= 3) {
            dst[dp++] = (uint8_t)(128U + (run - 3U));
            dst[dp++] = src[sp];
            sp += run;
        } else {
            size_t lit = 0;
            while (sp + lit < src_len && lit < 128) {
                if (sp + lit + 2 < src_len &&
                    src[sp + lit] == src[sp + lit + 1] &&
                    src[sp + lit] == src[sp + lit + 2]) {
                    break;
                }
                lit++;
            }
            dst[dp++] = (uint8_t)(lit - 1U);
            memcpy(dst + dp, src + sp, lit);
            dp += lit;
            sp += lit;
        }
    }
    return dp;
}

static bool hg_rle_decompress(const uint8_t *src, size_t src_len, uint8_t **out_buf, size_t *out_sz) {
    if (!src || src_len < 4 || !out_buf || !out_sz) return false;
    uint32_t orig_len = hg_be32(src);
    if (orig_len == 0 || orig_len > 524288U) return false;
    if (!*out_buf || *out_sz < orig_len) {
        free(*out_buf);
        *out_buf = (uint8_t *)malloc(orig_len);
        if (!*out_buf) { *out_sz = 0; return false; }
    }
    uint8_t *dst = *out_buf;
    size_t sp = 4, dp = 0;
    while (sp < src_len && dp < orig_len) {
        uint8_t t = src[sp++];
        if (t >= 128U) {
            size_t run = (size_t)(t - 128U) + 3U;
            if (sp >= src_len || dp + run > orig_len) return false;
            memset(dst + dp, src[sp++], run);
            dp += run;
        } else {
            size_t lit = (size_t)t + 1U;
            if (sp + lit > src_len || dp + lit > orig_len) return false;
            memcpy(dst + dp, src + sp, lit);
            sp += lit;
            dp += lit;
        }
    }
    if (dp != orig_len) return false;
    *out_sz = orig_len;
    return true;
}

void hg_net_broadcast_packet(HG_NetState *net, uint8_t type, const void *payload, uint32_t len, int skip_slot) {
    if (!net || !net->active) return;
    if (net->is_host) {
        for (int s = 1; s < HG_NET_MAX_PEERS; s++) {
            if (s == skip_slot) continue;
            if (net->client_fds[s] >= 0) {
                send_packet_fd(net->client_fds[s], type, payload, len);
            }
        }
    } else if (net->host_fd >= 0) {
        send_packet_fd(net->host_fd, type, payload, len);
    }
}
#define broadcast_packet hg_net_broadcast_packet

static void recalc_num_players(HG_NetState *net) {
    int cnt = 0;
    for (int i = 0; i < HG_NET_MAX_PEERS; i++) {
        if (net->slots[i].occupied) cnt++;
    }
    if (cnt < 1) cnt = 1;
    net->num_players = cnt;
}

void hg_net_reset_prediction(HG_NetState *net) {
    if (!net) return;
    net->local_act_seq  = 0;
    memset(net->host_ack_seq, 0, sizeof(net->host_ack_seq));
    net->pred_count     = 0;
    net->act_q_head     = 0;
    net->act_q_tail     = 0;
    net->has_world_sync = false;
}

void hg_net_host_broadcast_lobby(HG_NetState *net) {
    if (!net || !net->is_host) return;
    recalc_num_players(net);
    uint8_t buf[8 + 4 * 32 + HG_MAX_SAVE_SLOTS * 92];
    memset(buf, 0, sizeof(buf));
    buf[0] = (uint8_t)net->num_players;
    buf[1] = (uint8_t)net->game_mode;
    buf[2] = (uint8_t)net->action_map_idx;
    buf[3] = (uint8_t)net->mp_save_slot;
    for (int i = 0; i < HG_NET_MAX_PEERS; i++) {
        uint8_t *sb = buf + 8 + i * 32;
        sb[0] = net->slots[i].occupied ? 1 : 0;
        sb[1] = net->slots[i].ready    ? 1 : 0;
        sb[2] = (uint8_t)net->slots[i].char_id;
        sb[3] = net->slots[i].char_locked ? 1 : 0;
        sb[4] = (uint8_t)net->chsel_cursor[i];
        snprintf((char *)(sb + 8), 16, "%s", net->slots[i].name);
        uint64_t ah = (i == 0) ? net->local_asset_hash : net->slots[i].asset_hash;
        hg_wbe32(sb + 24, (uint32_t)(ah >> 32));
        hg_wbe32(sb + 28, (uint32_t)(ah & 0xFFFFFFFFULL));
    }
    /* Pack Host's 5 MP Save Slots so connected clients see Host's exact MP slots in real time! */
    for (int ms = 0; ms < HG_MAX_SAVE_SLOTS; ms++) {
        uint8_t *mb = buf + 8 + 4 * 32 + ms * 92;
        mb[0] = net->mp_slot_occupied[ms] ? 1 : 0;
        mb[1] = net->mp_slot_info[ms].alive_count;
        mb[2] = net->mp_slot_info[ms].num_players;
        mb[3] = 0;
        hg_wbe32(mb + 4, (uint32_t)net->mp_slot_info[ms].map_num);
        hg_wbe32(mb + 8, (uint32_t)net->mp_slot_info[ms].locn_idx);
        memcpy(mb + 12, net->mp_slot_info[ms].map_name, 48);
        memcpy(mb + 60, net->mp_slot_info[ms].timestamp, 32);
    }
    for (int s = 1; s < HG_NET_MAX_PEERS; s++) {
        if (net->client_fds[s] >= 0) {
            buf[4] = (uint8_t)s; /* Tell client its assigned slot! */
            send_packet_fd(net->client_fds[s], HG_NMSG_LOBBY_STATE, buf, (uint32_t)sizeof(buf));
        }
    }
}
#define host_broadcast_lobby hg_net_host_broadcast_lobby

void hg_net_set_status(HG_NetState *net, const char *msg) {
    if (!net) return;
    snprintf(net->status_msg, sizeof(net->status_msg), "%s", msg ? msg : "");
}

void hg_net_set_asset_hash(HG_NetState *net, uint64_t hash) {
    if (!net) return;
    net->local_asset_hash = hash;
    if (!net->active || net->is_host) {
        net->slots[0].asset_hash = hash;
    }
}

void hg_net_broadcast_status(HG_NetState *net, const char *msg) {
    if (!net) return;
    hg_net_set_status(net, msg);
    if (net->active) {
        uint8_t p[64];
        memset(p, 0, sizeof(p));
        if (msg) snprintf((char *)p, sizeof(p), "%s", msg);
        broadcast_packet(net, HG_NMSG_STATUS_MSG, p, sizeof(p), -1);
    }
}

void hg_net_refresh_mp_slots(HG_NetState *net) {
    if (!net) return;
    /* Connected clients display the Host's MP slots synced via HG_NMSG_LOBBY_STATE, never their own local files! */
    if (net->active && !net->is_host) return;
    for (int i = 0; i < HG_MAX_SAVE_SLOTS; i++) {
        net->mp_slot_occupied[i] = false;
        memset(&net->mp_slot_info[i], 0, sizeof(net->mp_slot_info[i]));
        char path[512];
        hg_get_save_slot_path(i, true, path, sizeof(path));
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        HG_SaveSlotHeader hdr;
        if (fread(&hdr, sizeof(hdr), 1, f) == 1 && hdr.magic == HG_SAVE_MAGIC) {
            hdr.map_name[sizeof(hdr.map_name) - 1] = '\0';
            hdr.timestamp[sizeof(hdr.timestamp) - 1] = '\0';
            net->mp_slot_info[i] = hdr;
            net->mp_slot_occupied[i] = true;
        }
        fclose(f);
    }
}

static void open_udp_discovery(HG_NetState *net) {
    if (!net || net->udp_fd >= 0) return;
    int fd = (int)socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) return;
    int one = 1;
    setsockopt(fd, HG_SOL_SOCKET, HG_SO_REUSEADDR, (const char *)&one, sizeof(one));
    setsockopt(fd, HG_SOL_SOCKET, HG_SO_BROADCAST, (const char *)&one, sizeof(one));
#ifdef HG_SO_REUSEPORT
    setsockopt(fd, HG_SOL_SOCKET, HG_SO_REUSEPORT, (const char *)&one, sizeof(one));
#endif
    set_nonblocking(fd);

    hg_sockaddr_in addr;
    HG_INIT_SIN(addr);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port        = htons(HG_NET_DISCO_PORT);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        /* Fallback unbound UDP socket so broadcast sending still works if port is already bound on same host */
    }
    net->udp_fd = fd;
}

void hg_net_init(HG_NetState *net) {
    if (!net) return;
#if defined(_WIN32)
    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);
#endif
    memset(net, 0, sizeof(*net));
    net->listen_fd = -1;
    net->host_fd   = -1;
    net->udp_fd    = -1;
    net->paused_by_slot = -1;
    for (int i = 0; i < HG_NET_MAX_PEERS; i++) {
        net->client_fds[i] = -1;
        net->slots[i].char_id = i;
        net->chsel_cursor[i]  = i;
        net->rx_buf[i] = (uint8_t *)malloc(HG_NET_RX_CAP);
    }
    snprintf(net->player_name, sizeof(net->player_name), "Mercenary1");
    snprintf(net->ip_port_str, sizeof(net->ip_port_str), "127.0.0.1:%d", HG_NET_DEFAULT_PORT);
    net->slots[0].occupied   = true;
    net->slots[0].ready      = true;
    net->slots[0].asset_hash = net->local_asset_hash;
    snprintf(net->slots[0].name, sizeof(net->slots[0].name), "%s", net->player_name);
    net->num_players = 1;
    hg_net_refresh_mp_slots(net);
    open_udp_discovery(net);
    hg_net_set_status(net, "Ready: Host a server or select a LAN server to Join");
}

void hg_net_disconnect(HG_NetState *net) {
    if (!net) return;
    if (net->listen_fd >= 0) { hg_closesocket(net->listen_fd); net->listen_fd = -1; }
    if (net->host_fd >= 0)   { hg_closesocket(net->host_fd);   net->host_fd   = -1; }
    for (int i = 0; i < HG_NET_MAX_PEERS; i++) {
        if (net->client_fds[i] >= 0) {
            hg_closesocket(net->client_fds[i]);
            net->client_fds[i] = -1;
        }
        net->rx_len[i]     = 0;
        net->last_rx_ms[i] = 0;
        memset(&net->slots[i], 0, sizeof(net->slots[i]));
        net->slots[i].char_id = i;
        net->chsel_cursor[i]  = i;
    }
    net->active              = false;
    net->is_host             = false;
    net->local_slot          = 0;
    net->num_players         = 1;
    net->session_num_players = 0;
    net->last_tx_ms          = 0;
    net->remote_paused       = false;
    net->paused_by_slot= -1;
    net->slots[0].occupied   = true;
    net->slots[0].ready      = true;
    net->slots[0].asset_hash = net->local_asset_hash;
    snprintf(net->slots[0].name, sizeof(net->slots[0].name), "%s", net->player_name);
    hg_net_reset_prediction(net);
    hg_net_refresh_mp_slots(net);
    hg_net_set_status(net, "Disconnected.");
}

void hg_net_shutdown(HG_NetState *net) {
    if (!net) return;
    hg_net_disconnect(net);
    if (net->udp_fd >= 0) { hg_closesocket(net->udp_fd); net->udp_fd = -1; }
    for (int i = 0; i < HG_NET_MAX_PEERS; i++) {
        free(net->rx_buf[i]);
        net->rx_buf[i] = NULL;
    }
    free(net->incoming_save_buf);
    net->incoming_save_buf = NULL;
    free(net->world_sync_buf);
    net->world_sync_buf = NULL;
}

static void parse_ip_port(const char *str, char *out_ip, size_t ip_cap, uint16_t *out_port) {
    *out_port = HG_NET_DEFAULT_PORT;
    snprintf(out_ip, ip_cap, "127.0.0.1");
    if (!str || !str[0]) return;
    while (*str == ' ' || *str == '\t') str++;
    const char *colon = strrchr(str, ':');
    if (colon) {
        size_t len = (size_t)(colon - str);
        while (len > 0 && (str[len - 1] == ' ' || str[len - 1] == '\t')) len--;
        if (len > 0 && len < ip_cap) {
            memcpy(out_ip, str, len);
            out_ip[len] = '\0';
        }
        int p = atoi(colon + 1);
        if (p > 0 && p <= 65535) *out_port = (uint16_t)p;
    } else {
        snprintf(out_ip, ip_cap, "%s", str);
    }
}

bool hg_net_start_host(HG_NetState *net, uint16_t port) {
    if (!net) return false;
    hg_net_disconnect(net);
    if (port == 0) {
        char ip_tmp[128];
        parse_ip_port(net->ip_port_str, ip_tmp, sizeof(ip_tmp), &port);
    }
    int fd = (int)socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        hg_net_set_status(net, "Error: Failed to create TCP host socket");
        return false;
    }
    int one = 1;
    setsockopt(fd, HG_SOL_SOCKET, HG_SO_REUSEADDR, (const char *)&one, sizeof(one));
    set_nonblocking(fd);

    hg_sockaddr_in addr;
    HG_INIT_SIN(addr);
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port        = htons(port);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0 || listen(fd, 4) != 0) {
        hg_closesocket(fd);
        hg_net_set_status(net, "Error: Port already in use");
        return false;
    }
    net->listen_fd           = fd;
    net->active              = true;
    net->is_host             = true;
    net->local_slot          = 0;
    net->num_players         = 1;
    net->session_num_players = 0;
    net->last_tx_ms          = (uint32_t)SDL_GetTicks();
    if (net->last_tx_ms == 0) net->last_tx_ms = 1U;
    net->slots[0].occupied   = true;
    net->slots[0].ready      = true;
    net->slots[0].asset_hash = net->local_asset_hash;
    snprintf(net->slots[0].name, sizeof(net->slots[0].name), "%s", net->player_name);
    hg_net_reset_prediction(net);
    hg_net_refresh_mp_slots(net);
    char msg[80];
    snprintf(msg, sizeof(msg), "Hosting on port %u (LAN Broadcast active)", (unsigned)port);
    hg_net_set_status(net, msg);
    return true;
}

bool hg_net_join_server(HG_NetState *net, const char *ip_port) {
    if (!net) return false;
    hg_net_disconnect(net);
    char ip[128];
    uint16_t port = HG_NET_DEFAULT_PORT;
    parse_ip_port(ip_port ? ip_port : net->ip_port_str, ip, sizeof(ip), &port);

    int fd = (int)socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        hg_net_set_status(net, "Error: Failed to create client socket");
        return false;
    }
    hg_sockaddr_in addr;
    HG_INIT_SIN(addr);
    addr.sin_port = htons(port);
    if (!hg_resolve_host_ipv4(ip, &addr.sin_addr.s_addr)) {
        hg_closesocket(fd);
        hg_net_set_status(net, "Error: Could not resolve host / IP");
        return false;
    }
    if (connect(fd, (struct sockaddr *)&addr, sizeof(addr)) != 0) {
        hg_closesocket(fd);
        hg_net_set_status(net, "Error: Connection refused by host");
        return false;
    }
    set_nonblocking(fd);
    set_nodelay(fd);
    net->host_fd             = fd;
    net->active              = true;
    net->is_host             = false;
    net->local_slot          = 1;
    net->session_num_players = 0;
    net->last_rx_ms[0]       = (uint32_t)SDL_GetTicks();
    if (net->last_rx_ms[0] == 0) net->last_rx_ms[0] = 1U;
    net->last_tx_ms          = net->last_rx_ms[0];
    hg_net_reset_prediction(net);

    uint8_t hello[32];
    memset(hello, 0, sizeof(hello));
    snprintf((char *)hello, 24, "%s", net->player_name);
    hg_wbe32(hello + 24, (uint32_t)(net->local_asset_hash >> 32));
    hg_wbe32(hello + 28, (uint32_t)(net->local_asset_hash & 0xFFFFFFFFULL));
    send_packet_fd(fd, HG_NMSG_HELLO, hello, 32);

    char msg[80];
    snprintf(msg, sizeof(msg), "Connected to %s:%u", ip, (unsigned)port);
    hg_net_set_status(net, msg);
    return true;
}

void hg_net_send_chsl_update(HG_NetState *net, int slot, int cursor_cid, bool locked) {
    if (!net || slot < 0 || slot >= HG_NET_MAX_PEERS) return;
    net->chsel_cursor[slot]      = cursor_cid;
    net->slots[slot].char_id     = cursor_cid;
    net->slots[slot].char_locked = locked;
    if (!net->active) return;
    uint8_t p[4] = { (uint8_t)slot, (uint8_t)cursor_cid, locked ? 1 : 0, 0 };
    broadcast_packet(net, HG_NMSG_CHSEL_UPDATE, p, 4, -1);
}

void hg_net_send_chsl_launch(HG_NetState *net, int act_map, const int squad_ids[4], int num_players, uint32_t rng_seed) {
    if (!net || !net->active || !net->is_host) return;
    net->session_num_players = (num_players >= 1 && num_players <= 4) ? num_players : net->num_players;
    uint8_t p[12];
    hg_wbe16(p + 0, (uint16_t)act_map);
    p[2] = (uint8_t)num_players;
    p[3] = 0;
    for (int i = 0; i < 4; i++) p[4 + i] = (uint8_t)squad_ids[i];
    hg_wbe32(p + 8, rng_seed);
    broadcast_packet(net, HG_NMSG_CHSEL_LAUNCH, p, 12, -1);
}

void hg_net_send_wmap_state(HG_NetState *net, int cam_x, int cam_y, int cur_x, int cur_y, int wm_locn, int prompt_locn) {
    if (!net || !net->active || !net->is_host) return;
    uint8_t p[12];
    hg_wbe16(p + 0, (uint16_t)cam_x);
    hg_wbe16(p + 2, (uint16_t)cam_y);
    hg_wbe16(p + 4, (uint16_t)cur_x);
    hg_wbe16(p + 6, (uint16_t)cur_y);
    hg_wbe16(p + 8, (uint16_t)wm_locn);
    hg_wbe16(p + 10, (uint16_t)(int16_t)prompt_locn);
    broadcast_packet(net, HG_NMSG_WMAP_STATE, p, 12, -1);
}

void hg_net_send_wmap_launch(HG_NetState *net, int locn_idx, bool launch_3d, uint32_t rng_seed) {
    if (!net || !net->active || !net->is_host) return;
    net->session_num_players = net->num_players;
    uint8_t p[8];
    hg_wbe16(p + 0, (uint16_t)locn_idx);
    p[2] = launch_3d ? 1 : 0;
    p[3] = 0;
    hg_wbe32(p + 4, rng_seed);
    broadcast_packet(net, HG_NMSG_WMAP_LAUNCH, p, 8, -1);
}

static void record_client_prediction(HG_NetState *net, uint32_t seq, uint8_t p_idx, uint8_t act, int16_t a0, int16_t a1) {
    if (!net || !net->active || net->is_host) return;
    if (net->pred_count >= 64) {
        memmove(&net->pred_ring[0], &net->pred_ring[1], 63 * sizeof(net->pred_ring[0]));
        net->pred_count = 63;
    }
    int idx = net->pred_count++;
    net->pred_ring[idx].seq        = seq;
    net->pred_ring[idx].player_idx = p_idx;
    net->pred_ring[idx].action     = act;
    net->pred_ring[idx].arg0       = a0;
    net->pred_ring[idx].arg1       = a1;
}

void hg_net_send_game_action(HG_NetState *net, int player_idx, int action) {
    if (!net || !net->active) return;
    uint32_t seq = ++net->local_act_seq;
    record_client_prediction(net, seq, (uint8_t)player_idx, (uint8_t)action, 0, 0);
    uint8_t p[6];
    p[0] = (uint8_t)player_idx;
    p[1] = (uint8_t)action;
    hg_wbe32(p + 2, seq);
    broadcast_packet(net, HG_NMSG_GAME_ACTION, p, 6, -1);
}

void hg_net_send_mouse_click(HG_NetState *net, int sx320, int sy256, bool rmb) {
    if (!net || !net->active) return;
    uint32_t seq = ++net->local_act_seq;
    record_client_prediction(net, seq, rmb ? 255U : 254U, (uint8_t)net->local_slot, (int16_t)sx320, (int16_t)sy256);
    uint8_t p[10];
    hg_wbe16(p + 0, (uint16_t)(int16_t)sx320);
    hg_wbe16(p + 2, (uint16_t)(int16_t)sy256);
    p[4] = rmb ? 1 : 0;
    p[5] = (uint8_t)net->local_slot;
    hg_wbe32(p + 6, seq);
    broadcast_packet(net, HG_NMSG_MOUSE_CLICK, p, 10, -1);
}

void hg_net_send_return_lobby(HG_NetState *net, const char *reason) {
    if (!net) return;
    hg_net_reset_prediction(net);
    for (int i = 0; i < HG_NET_MAX_PEERS; i++) {
        net->slots[i].char_locked = false;
        if (i > 0) net->slots[i].ready = false;
    }
    if (reason) hg_net_set_status(net, reason);
    if (net->active) {
        uint8_t p[64];
        memset(p, 0, sizeof(p));
        if (reason) snprintf((char *)p, sizeof(p), "%s", reason);
        broadcast_packet(net, HG_NMSG_RETURN_LOBBY, p, 64, -1);
        if (net->is_host) host_broadcast_lobby(net);
    }
}

void hg_net_send_restart_level(HG_NetState *net, int map_num, uint32_t rng_seed) {
    if (!net || !net->active || !net->is_host) return;
    uint8_t p[8];
    hg_wbe16(p + 0, (uint16_t)map_num);
    hg_wbe16(p + 2, 0);
    hg_wbe32(p + 4, rng_seed);
    broadcast_packet(net, HG_NMSG_RESTART_LEVEL, p, 8, -1);
}

void hg_net_send_goto_wmap(HG_NetState *net, int wm_locn, int wm_last_locn,
                           int cam_x, int cam_y, int cur_x, int cur_y,
                           const uint8_t completed_locns[32]) {
    if (!net || !net->active || !net->is_host) return;
    uint8_t p[12 + 32];
    hg_wbe16(p + 0, (uint16_t)cam_x);
    hg_wbe16(p + 2, (uint16_t)cam_y);
    hg_wbe16(p + 4, (uint16_t)cur_x);
    hg_wbe16(p + 6, (uint16_t)cur_y);
    hg_wbe16(p + 8, (uint16_t)wm_locn);
    hg_wbe16(p + 10, (uint16_t)wm_last_locn);
    if (completed_locns) memcpy(p + 12, completed_locns, 32);
    else                 memset(p + 12, 0, 32);
    broadcast_packet(net, HG_NMSG_GOTO_WMAP, p, sizeof(p), -1);
}

void hg_net_broadcast_save_state(HG_NetState *net, const void *save_state, size_t save_sz) {
    if (!net || !net->active || !net->is_host || !save_state || save_sz == 0) return;
    net->session_num_players = net->num_players;
    broadcast_packet(net, HG_NMSG_SAVE_SYNC, save_state, (uint32_t)save_sz, -1);
}

void hg_net_broadcast_world_sync(HG_NetState *net, const void *sync_data, size_t sync_sz) {
    if (!net || !net->active || !net->is_host || !sync_data || sync_sz == 0) return;
    size_t cap = 4 + sync_sz + (sync_sz / 128) + 32;
    uint8_t *cbuf = (uint8_t *)malloc(cap);
    if (cbuf) {
        size_t clen = hg_rle_compress((const uint8_t *)sync_data, sync_sz, cbuf, cap);
        if (clen > 0 && clen < sync_sz) {
            broadcast_packet(net, HG_NMSG_WORLD_SYNC_RLE, cbuf, (uint32_t)clen, -1);
            free(cbuf);
            return;
        }
        free(cbuf);
    }
    broadcast_packet(net, HG_NMSG_WORLD_SYNC, sync_data, (uint32_t)sync_sz, -1);
}

static int handle_incoming_packet(HG_NetState *net, int from_slot, int current_scene, uint8_t type, const uint8_t *pay, uint32_t len) {
    int ret_act = HG_NET_ACT_NONE;
    if (type == HG_NMSG_HELLO && net->is_host && len >= 24) {
        snprintf(net->slots[from_slot].name, sizeof(net->slots[from_slot].name), "%.15s", (const char *)pay);
        net->slots[from_slot].occupied    = true;
        net->slots[from_slot].ready       = false;
        net->slots[from_slot].char_locked = false;
        net->slots[from_slot].char_id     = from_slot;
        net->slots[from_slot].asset_hash  = (len >= 32)
            ? (((uint64_t)hg_be32(pay + 24) << 32) | (uint64_t)hg_be32(pay + 28))
            : 0ULL;
        net->chsel_cursor[from_slot]      = from_slot;
        host_broadcast_lobby(net);
        char msg[80];
        snprintf(msg, sizeof(msg), "%s joined slot P%d", net->slots[from_slot].name, from_slot + 1);
        hg_net_set_status(net, msg);
    } else if (type == HG_NMSG_LOBBY_STATE && !net->is_host && len >= 8 + 4 * 32) {
        net->num_players    = pay[0];
        net->game_mode      = pay[1];
        net->action_map_idx = pay[2];
        net->mp_save_slot   = pay[3];
        net->local_slot     = pay[4];
        for (int i = 0; i < HG_NET_MAX_PEERS; i++) {
            const uint8_t *sb = pay + 8 + i * 32;
            net->slots[i].occupied = (sb[0] != 0);
            net->slots[i].ready    = (sb[1] != 0);
            /* Never overwrite active Character Select locks/IDs with delayed Lobby packets! */
            if (current_scene != 3) {
                net->slots[i].char_id     = sb[2];
                net->slots[i].char_locked = (sb[3] != 0);
                net->chsel_cursor[i]      = sb[4];
            }
            memcpy(net->slots[i].name, sb + 8, 15);
            net->slots[i].name[15] = '\0';
            net->slots[i].asset_hash = ((uint64_t)hg_be32(sb + 24) << 32) | (uint64_t)hg_be32(sb + 28);
        }
        if (len >= 8 + 4 * 32 + HG_MAX_SAVE_SLOTS * 92) {
            for (int ms = 0; ms < HG_MAX_SAVE_SLOTS; ms++) {
                const uint8_t *mb = pay + 8 + 4 * 32 + ms * 92;
                net->mp_slot_occupied[ms] = (mb[0] != 0);
                memset(&net->mp_slot_info[ms], 0, sizeof(net->mp_slot_info[ms]));
                if (net->mp_slot_occupied[ms]) {
                    net->mp_slot_info[ms].magic       = HG_SAVE_MAGIC;
                    net->mp_slot_info[ms].alive_count = mb[1];
                    net->mp_slot_info[ms].num_players = mb[2];
                    net->mp_slot_info[ms].map_num     = (int32_t)hg_be32(mb + 4);
                    net->mp_slot_info[ms].locn_idx    = (int32_t)hg_be32(mb + 8);
                    memcpy(net->mp_slot_info[ms].map_name, mb + 12, 47);
                    net->mp_slot_info[ms].map_name[47] = '\0';
                    memcpy(net->mp_slot_info[ms].timestamp, mb + 60, 31);
                    net->mp_slot_info[ms].timestamp[31] = '\0';
                }
            }
        }
    } else if (type == HG_NMSG_READY_TOGGLE && net->is_host && len >= 2) {
        int s = pay[0];
        if (s >= 1 && s < HG_NET_MAX_PEERS && net->slots[s].occupied) {
            net->slots[s].ready = (pay[1] != 0);
            host_broadcast_lobby(net);
        }
    } else if (type == HG_NMSG_START_CHSEL && !net->is_host) {
        for (int i = 0; i < HG_NET_MAX_PEERS; i++) {
            net->slots[i].char_locked = false;
            net->slots[i].char_id     = 0;
            net->chsel_cursor[i]      = 0;
        }
        net->session_num_players = net->num_players;
        ret_act = HG_NET_ACT_START_CHSEL;
    } else if (type == HG_NMSG_CHSEL_UPDATE && len >= 3) {
        int s = pay[0];
        int cid = pay[1];
        bool lck = (pay[2] != 0);
        int req_squad = (net->num_players <= 2) ? 4 : net->num_players;
        if (s >= 0 && s < req_squad && cid >= 0 && cid < 12) {
            if (net->is_host) {
                int owner_p = (net->num_players <= 1) ? 0 : ((net->num_players == 2) ? (s / 2) : s);
                if (owner_p == from_slot) {
                    /* Verify character isn't already locked by another mercenary slot! */
                    if (lck) {
                        for (int k = 0; k < req_squad; k++) {
                            if (k != s && net->slots[k].char_locked && net->slots[k].char_id == cid) {
                                lck = false;
                                break;
                            }
                        }
                    }
                    net->chsel_cursor[s]      = cid;
                    net->slots[s].char_id     = cid;
                    net->slots[s].char_locked = lck;
                    uint8_t out_p[4] = { (uint8_t)s, (uint8_t)cid, lck ? 1 : 0, 0 };
                    broadcast_packet(net, HG_NMSG_CHSEL_UPDATE, out_p, 4, -1);
                }
            } else {
                net->chsel_cursor[s]      = cid;
                net->slots[s].char_id     = cid;
                net->slots[s].char_locked = lck;
            }
        }
    } else if (type == HG_NMSG_CHSEL_LAUNCH && !net->is_host && len >= 8) {
        net->launch_act_map      = (int)hg_be16(pay + 0);
        net->num_players         = pay[2];
        net->session_num_players = pay[2];
        for (int i = 0; i < 4; i++) net->slots[i].char_id = pay[4 + i];
        net->launch_rng_seed     = (len >= 12) ? hg_be32(pay + 8) : 0x54312142U;
        hg_net_reset_prediction(net);
        net->has_chsl_launch = true;
    } else if (type == HG_NMSG_WMAP_STATE && !net->is_host && len >= 12) {
        net->sync_wm_cam_x  = (int)hg_be16(pay + 0);
        net->sync_wm_cam_y  = (int)hg_be16(pay + 2);
        net->sync_wm_cur_x  = (int)hg_be16(pay + 4);
        net->sync_wm_cur_y  = (int)hg_be16(pay + 6);
        net->sync_wm_locn   = (int)hg_be16(pay + 8);
        net->sync_wm_prompt = (int)(int16_t)hg_be16(pay + 10);
        net->has_wmap_sync  = true;
    } else if (type == HG_NMSG_WMAP_LAUNCH && !net->is_host && len >= 3) {
        net->launch_locn_idx  = (int)hg_be16(pay + 0);
        if (len >= 8) net->launch_rng_seed = hg_be32(pay + 4);
        if (pay[2] == 0) net->has_wmap_launch = true;
        else {
            hg_net_reset_prediction(net);
            net->has_brief_launch = true;
        }
    } else if (type == HG_NMSG_GAME_ACTION && len >= 2) {
        uint32_t seq = (len >= 6) ? hg_be32(pay + 2) : 0;
        int next_t = (net->act_q_tail + 1) & 127;
        if (next_t != net->act_q_head) {
            net->act_queue[net->act_q_tail].player_idx = pay[0];
            net->act_queue[net->act_q_tail].action     = pay[1];
            net->act_queue[net->act_q_tail].from_slot  = (uint8_t)(from_slot & 3);
            net->act_queue[net->act_q_tail].arg0       = 0;
            net->act_queue[net->act_q_tail].arg1       = 0;
            net->act_queue[net->act_q_tail].seq        = seq;
            net->act_q_tail = next_t;
        }
        if (net->is_host) {
            broadcast_packet(net, HG_NMSG_GAME_ACTION, pay, len, from_slot);
        }
    } else if (type == HG_NMSG_MOUSE_CLICK && len >= 5) {
        uint32_t seq = (len >= 10) ? hg_be32(pay + 6) : 0;
        int next_t = (net->act_q_tail + 1) & 127;
        if (next_t != net->act_q_head) {
            net->act_queue[net->act_q_tail].player_idx = pay[4] ? 255U : 254U; /* 254=LMB click, 255=RMB click */
            net->act_queue[net->act_q_tail].action     = (len >= 6) ? pay[5] : 0;
            net->act_queue[net->act_q_tail].from_slot  = (uint8_t)(from_slot & 3);
            net->act_queue[net->act_q_tail].arg0       = (int16_t)hg_be16(pay + 0);
            net->act_queue[net->act_q_tail].arg1       = (int16_t)hg_be16(pay + 2);
            net->act_queue[net->act_q_tail].seq        = seq;
            net->act_q_tail = next_t;
        }
        if (net->is_host) {
            broadcast_packet(net, HG_NMSG_MOUSE_CLICK, pay, len, from_slot);
        }
    } else if (type == HG_NMSG_WORLD_SYNC && !net->is_host && len > 0) {
        /* Authoritative snapshot supersedes any earlier queued actions on this TCP stream */
        net->act_q_head = 0;
        net->act_q_tail = 0;
        if (!net->world_sync_buf || net->world_sync_sz < len) {
            free(net->world_sync_buf);
            net->world_sync_buf = (uint8_t *)malloc(len);
        }
        if (net->world_sync_buf) {
            memcpy(net->world_sync_buf, pay, len);
            net->world_sync_sz  = len;
            net->has_world_sync = true;
        }
    } else if (type == HG_NMSG_WORLD_SYNC_RLE && !net->is_host && len >= 4) {
        /* Authoritative compressed snapshot supersedes any earlier queued actions on this TCP stream */
        net->act_q_head = 0;
        net->act_q_tail = 0;
        if (hg_rle_decompress(pay, len, &net->world_sync_buf, &net->world_sync_sz)) {
            net->has_world_sync = true;
        }
    } else if (type == HG_NMSG_PAUSE_STATE && len >= 2) {
        int s = pay[0];
        bool paused = (pay[1] != 0);
        net->remote_paused  = paused;
        net->paused_by_slot = paused ? s : -1;
        if (net->is_host) {
            broadcast_packet(net, HG_NMSG_PAUSE_STATE, pay, 2, from_slot);
        }
    } else if (type == HG_NMSG_STATUS_MSG && len > 0) {
        char sbuf[80];
        size_t cp = (len < sizeof(sbuf) - 1) ? len : (sizeof(sbuf) - 1);
        memcpy(sbuf, pay, cp);
        sbuf[cp] = '\0';
        if (sbuf[0]) hg_net_set_status(net, sbuf);
    } else if (type == HG_NMSG_RETURN_LOBBY) {
        hg_net_reset_prediction(net);
        for (int i = 0; i < HG_NET_MAX_PEERS; i++) {
            net->slots[i].char_locked = false;
            if (i > 0) net->slots[i].ready = false;
        }
        if (len > 0 && pay[0]) hg_net_set_status(net, (const char *)pay);
        if (net->is_host) {
            broadcast_packet(net, HG_NMSG_RETURN_LOBBY, pay, len, from_slot);
            host_broadcast_lobby(net);
        }
        net->has_return_lobby = true;
        ret_act = HG_NET_ACT_GOTO_LOBBY;
    } else if (type == HG_NMSG_SAVE_SYNC && !net->is_host && len > 0) {
        hg_net_reset_prediction(net);
        free(net->incoming_save_buf);
        net->incoming_save_buf = (uint8_t *)malloc(len);
        if (net->incoming_save_buf) {
            memcpy(net->incoming_save_buf, pay, len);
            net->incoming_save_sz   = len;
            net->has_incoming_save  = true;
            ret_act = HG_NET_ACT_START_LOAD;
        }
    } else if (type == HG_NMSG_RESTART_LEVEL && !net->is_host && len >= 8) {
        hg_net_reset_prediction(net);
        net->restart_map_num   = (int)hg_be16(pay + 0);
        net->launch_rng_seed   = hg_be32(pay + 4);
        net->has_restart_level = true;
    } else if (type == HG_NMSG_GOTO_WMAP && !net->is_host && len >= 12 + 32) {
        net->sync_wm_cam_x     = (int)hg_be16(pay + 0);
        net->sync_wm_cam_y     = (int)hg_be16(pay + 2);
        net->sync_wm_cur_x     = (int)hg_be16(pay + 4);
        net->sync_wm_cur_y     = (int)hg_be16(pay + 6);
        net->sync_wm_locn      = (int)hg_be16(pay + 8);
        net->goto_wm_last_locn = (int)hg_be16(pay + 10);
        net->sync_wm_prompt    = -1;
        memcpy(net->goto_wm_completed, pay + 12, 32);
        net->has_goto_wmap     = true;
    } else if (type == HG_NMSG_PING) {
        /* Keepalive heartbeat: last_rx_ms already refreshed in poll_stream_fd */
    }
    return ret_act;
}

static int poll_stream_fd(HG_NetState *net, int slot_idx, int fd, int current_scene, bool *out_closed) {
    *out_closed = false;
    if (fd < 0 || !net->rx_buf[slot_idx]) return HG_NET_ACT_NONE;
    for (;;) {
        int avail = HG_NET_RX_CAP - net->rx_len[slot_idx];
        if (avail <= 0) break;
        int n = (int)recv(fd, (char *)(net->rx_buf[slot_idx] + net->rx_len[slot_idx]), avail, 0);
        if (n > 0) {
            uint32_t rx_now = (uint32_t)SDL_GetTicks();
            net->last_rx_ms[slot_idx] = rx_now ? rx_now : 1U;
            net->rx_len[slot_idx] += n;
        } else if (n == 0) {
            *out_closed = true;
            return HG_NET_ACT_NONE;
        } else {
#if defined(_WIN32)
            int err = WSAGetLastError();
            if (err != WSAEWOULDBLOCK) { *out_closed = true; return HG_NET_ACT_NONE; }
#else
            if (errno != HG_EAGAIN && errno != HG_EINTR) { *out_closed = true; return HG_NET_ACT_NONE; }
#endif
            break;
        }
    }
    int ret_act = HG_NET_ACT_NONE;
    while (net->rx_len[slot_idx] >= 5) {
        uint8_t type = net->rx_buf[slot_idx][0];
        uint32_t plen = hg_be32(net->rx_buf[slot_idx] + 1);
        if (plen > 524288U) { *out_closed = true; return ret_act; }
        if ((uint32_t)net->rx_len[slot_idx] < 5U + plen) break;
        int act = handle_incoming_packet(net, slot_idx, current_scene, type, net->rx_buf[slot_idx] + 5, plen);
        if (act != HG_NET_ACT_NONE) ret_act = act;
        int rem = net->rx_len[slot_idx] - (int)(5U + plen);
        if (rem > 0) memmove(net->rx_buf[slot_idx], net->rx_buf[slot_idx] + 5U + plen, (size_t)rem);
        net->rx_len[slot_idx] = rem;
    }
    return ret_act;
}

int hg_net_poll(HG_NetState *net, int current_scene, bool local_settings_open) {
    if (!net) return HG_NET_ACT_NONE;
    uint32_t now_ms = (uint32_t)SDL_GetTicks();

    /* 1. UDP LAN Discovery Beacon (broadcast every 1000ms when hosting; always listen for LAN servers) */
    if (net->udp_fd >= 0) {
        if (net->active && net->is_host && (now_ms - net->last_beacon_ms >= 1000U)) {
            net->last_beacon_ms = now_ms;
            char ip_tmp[128];
            uint16_t host_port = HG_NET_DEFAULT_PORT;
            parse_ip_port(net->ip_port_str, ip_tmp, sizeof(ip_tmp), &host_port);
            uint8_t bcn[36];
            memset(bcn, 0, sizeof(bcn));
            memcpy(bcn, "HGLN", 4);
            hg_wbe16(bcn + 4, host_port);
            bcn[6] = (uint8_t)net->num_players;
            bcn[7] = 4;
            bcn[8] = (uint8_t)net->game_mode;
            bcn[9] = (uint8_t)k_mp_action_maps[net->action_map_idx % 17];
            snprintf((char *)(bcn + 10), 24, "%s", net->player_name);

            hg_sockaddr_in baddr;
            HG_INIT_SIN(baddr);
            baddr.sin_port        = htons(HG_NET_DISCO_PORT);
            baddr.sin_addr.s_addr = htonl(INADDR_BROADCAST);
            sendto(net->udp_fd, (const char *)bcn, sizeof(bcn), 0, (struct sockaddr *)&baddr, sizeof(baddr));
            baddr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            sendto(net->udp_fd, (const char *)bcn, sizeof(bcn), 0, (struct sockaddr *)&baddr, sizeof(baddr));
        }

        uint8_t rbuf[64];
        hg_sockaddr_in from;
        socklen_t flen = sizeof(from);
        while (recvfrom(net->udp_fd, (char *)rbuf, sizeof(rbuf), 0, (struct sockaddr *)&from, &flen) >= 34) {
            if (memcmp(rbuf, "HGLN", 4) != 0) continue;
            uint16_t sport = hg_be16(rbuf + 4);
            char sip[32];
            hg_format_ipv4(from.sin_addr.s_addr, sip, sizeof(sip));
            int idx = -1;
            for (int i = 0; i < net->lan_count; i++) {
                if (strcmp(net->lan_servers[i].ip_str, sip) == 0 && net->lan_servers[i].port == sport) {
                    idx = i; break;
                }
            }
            if (idx < 0 && net->lan_count < HG_NET_MAX_LAN) idx = net->lan_count++;
            if (idx >= 0) {
                HG_LanServerInfo *ls = &net->lan_servers[idx];
                snprintf(ls->ip_str, sizeof(ls->ip_str), "%s", sip);
                ls->port         = sport;
                ls->cur_players  = rbuf[6];
                ls->max_players  = rbuf[7];
                ls->game_mode    = rbuf[8];
                ls->map_num      = rbuf[9];
                memcpy(ls->host_name, rbuf + 10, 23);
                ls->host_name[23]= '\0';
                ls->last_seen_ms = now_ms;
            }
            flen = sizeof(from);
        }
        /* Prune stale LAN servers not seen for 5 seconds */
        for (int i = 0; i < net->lan_count; ) {
            if (now_ms - net->lan_servers[i].last_seen_ms > 5000U) {
                for (int k = i; k + 1 < net->lan_count; k++) net->lan_servers[k] = net->lan_servers[k + 1];
                net->lan_count--;
            } else {
                i++;
            }
        }
    }

    if (!net->active) return HG_NET_ACT_NONE;

    /* 2. Sync Options Pause state across all peers when in-game (scene == 0) */
    if (current_scene == 0 && local_settings_open != net->local_opt_open) {
        net->local_opt_open = local_settings_open;
        uint8_t p[2] = { (uint8_t)net->local_slot, local_settings_open ? 1 : 0 };
        broadcast_packet(net, HG_NMSG_PAUSE_STATE, p, 2, -1);
    }

    /* 2b. Periodic TCP heartbeat keepalive (every 1500 ms) to detect abrupt/silent peer loss */
    if ((int32_t)(now_ms - net->last_tx_ms) >= 1500) {
        net->last_tx_ms = now_ms ? now_ms : 1U;
        broadcast_packet(net, HG_NMSG_PING, NULL, 0, -1);
    }

    int ret_act = HG_NET_ACT_NONE;
    if (net->is_host) {
        /* Accept new clients if in lobby (scene == 8) */
        if (net->listen_fd >= 0) {
            hg_sockaddr_in caddr;
            socklen_t clen = sizeof(caddr);
            int cfd = (int)accept(net->listen_fd, (struct sockaddr *)&caddr, &clen);
            if (cfd >= 0) {
                int free_slot = -1;
                if (current_scene == 8) {
                    for (int s = 1; s < HG_NET_MAX_PEERS; s++) {
                        if (!net->slots[s].occupied) { free_slot = s; break; }
                    }
                }
                if (free_slot < 0) {
                    hg_closesocket(cfd);
                } else {
                    set_nonblocking(cfd);
                    set_nodelay(cfd);
                    net->client_fds[free_slot] = cfd;
                    net->rx_len[free_slot]     = 0;
                    net->last_rx_ms[free_slot] = now_ms ? now_ms : 1U;
                    net->slots[free_slot].occupied = true;
                    net->slots[free_slot].ready    = false;
                    snprintf(net->slots[free_slot].name, sizeof(net->slots[free_slot].name), "Player%d", free_slot + 1);
                    host_broadcast_lobby(net);
                }
            }
        }
        /* Poll each connected client */
        for (int s = 1; s < HG_NET_MAX_PEERS; s++) {
            if (net->client_fds[s] < 0) continue;
            bool closed = false;
            bool timed_out = false;
            int act = poll_stream_fd(net, s, net->client_fds[s], current_scene, &closed);
            if (act != HG_NET_ACT_NONE) ret_act = act;
            if (!closed && net->last_rx_ms[s] != 0 && (int32_t)(now_ms - net->last_rx_ms[s]) > 8000) {
                closed = true;
                timed_out = true;
            }
            if (closed) {
                char dmsg[80];
                snprintf(dmsg, sizeof(dmsg),
                         timed_out ? "%s (P%d) timed out - Host Auto-saved!" : "%s (P%d) disconnected - Host Auto-saved!",
                         net->slots[s].name, s + 1);
                hg_closesocket(net->client_fds[s]);
                net->client_fds[s] = -1;
                net->rx_len[s]     = 0;
                net->last_rx_ms[s] = 0;
                memset(&net->slots[s], 0, sizeof(net->slots[s]));
                net->slots[s].char_id = s;
                if (current_scene == 0) {
                    net->pending_disconnect_autosave = true;
                }
                if (current_scene != 8) {
                    hg_net_send_return_lobby(net, dmsg);
                    ret_act = HG_NET_ACT_GOTO_LOBBY;
                } else {
                    host_broadcast_lobby(net);
                    hg_net_set_status(net, dmsg);
                }
            }
        }
    } else {
        bool closed = false;
        bool timed_out = false;
        int act = poll_stream_fd(net, 0, net->host_fd, current_scene, &closed);
        if (act != HG_NET_ACT_NONE) ret_act = act;
        if (!closed && net->last_rx_ms[0] != 0 && (int32_t)(now_ms - net->last_rx_ms[0]) > 8000) {
            closed = true;
            timed_out = true;
        }
        if (closed) {
            /* Only the Host auto-saves on disconnect; clients simply return to Lobby! */
            hg_net_disconnect(net);
            hg_net_set_status(net, timed_out ? "Connection timed out - Returned to Lobby." : "Disconnected from Host - Returned to Lobby.");
            ret_act = HG_NET_ACT_GOTO_LOBBY;
        }
    }
    return ret_act;
}
