/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#ifndef MOSL_OS_NET_H
    #define MOSL_OS_NET_H

    #include "os_sockets.h"

typedef int (WSAAPI *last_error_t)(void);
typedef void (WSAAPI *set_error_t)(int error);
typedef int (WSAAPI *ioctl_t)(SOCKET s, long command, u_long *value);
typedef int (WSAAPI *wsa_ioctl_t)(SOCKET s, DWORD code, LPVOID in,
    DWORD in_size, LPVOID out, DWORD out_size, LPDWORD got,
    LPWSAOVERLAPPED overlapped, LPWSAOVERLAPPED_COMPLETION_ROUTINE done);
typedef int (WSAAPI *send_to_t)(SOCKET s, const char *bytes, int len,
    int flags, const struct sockaddr *to, int size);
typedef int (WSAAPI *receive_from_t)(SOCKET s, char *room, int len,
    int flags, struct sockaddr *from, int *size);
typedef int (WSAAPI *listen_t)(SOCKET s, int backlog);
typedef SOCKET (WSAAPI *accept_t)(SOCKET s, struct sockaddr *at, int *size);
typedef int (WSAAPI *connect_t)(SOCKET s, const struct sockaddr *to,
    int size);
typedef int (WSAAPI *send_t)(SOCKET s, const char *bytes, int len, int flags);
typedef int (WSAAPI *receive_t)(SOCKET s, char *room, int len, int flags);
typedef int (WSAAPI *select_t)(int count, fd_set *reads, fd_set *writes,
    fd_set *errors, const struct timeval *time);
typedef int (WSAAPI *option_t)(SOCKET s, int level, int name, char *value,
    int *size);

enum net_call : uint32_t {
    NET_STARTUP,
    NET_CLEANUP,
    NET_ERROR,
    NET_SET_ERROR,
    NET_SOCKET,
    NET_CLOSE,
    NET_BIND,
    NET_NAME,
    NET_IOCTL,
    NET_WSA_IOCTL,
    NET_SEND_TO,
    NET_RECEIVE_FROM,
    NET_LISTEN,
    NET_ACCEPT,
    NET_CONNECT,
    NET_SEND,
    NET_RECEIVE,
    NET_SELECT,
    NET_OPTION,
    NET_CALLS
};

    #define NET_CALL(s, type, at) ((type)(s)->calls[(at)])

constexpr DWORD OS_UDP_CONNRESET = 0x9800000C;
constexpr int OS_INT_MOST = 0x7FFFFFFF;

struct os_socket {
    HMODULE library;
    SOCKET handle;
    bool started;
    void *calls[NET_CALLS];
};

os_socket_t *os_net_start(void);

void os_net_end(os_socket_t *s);

int os_net_get_error(const os_socket_t *s);

os_socket_t *os_net_make(int type, int protocol, const os_address_t *at);

void os_net_put(struct sockaddr_in *in, const os_address_t *at);

void os_net_take(os_address_t *at, const struct sockaddr_in *in);

int os_net_select(const os_socket_t *s, bool write, uint64_t nanos);

int os_net_clamp(size_t len);

#endif
