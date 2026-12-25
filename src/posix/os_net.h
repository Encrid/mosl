/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#ifndef MOSL_OS_NET_H
    #define MOSL_OS_NET_H

    #include <fcntl.h>
    #include <netinet/in.h>
    #include <sys/socket.h>

    #include "os.h"
    #include "../common/os_common.h"

    #ifdef MSG_NOSIGNAL
constexpr int OS_SEND_FLAGS = MSG_NOSIGNAL;
    #else
constexpr int OS_SEND_FLAGS = 0;
    #endif

    #if defined(MOSL_CUT_GIVEN) && !defined(MOSL_TEST_BUILD)
        #error "MOSL_CUT_GIVEN cuts a step: only a test build sets it"
    #endif

    #if defined(SOCK_CLOEXEC) && !defined(MOSL_CUT_GIVEN)
constexpr int OS_SOCKET_FLAGS = SOCK_CLOEXEC;
    #else
constexpr int OS_SOCKET_FLAGS = 0;
    #endif

    #if defined(MOSL_CUT_GIVEN) && !defined(SOCK_CLOEXEC)
constexpr int OS_SOCKET_KEPT = 0;
    #else
constexpr int OS_SOCKET_KEPT = FD_CLOEXEC;
    #endif

constexpr int OS_SEND_ROOM = 65536;

struct os_socket {
    int handle;
};

bool os_net_is_waiting(void);

os_socket_t *os_net_make(int type, const os_address_t *at);

void os_net_set_nonblocking(int handle);

void os_net_end(os_socket_t *s);

void os_net_put(struct sockaddr_in *in, const os_address_t *at);

void os_net_take(os_address_t *at, const struct sockaddr_in *in);

int os_net_poll(const os_socket_t *s, bool write, uint64_t nanos);

#endif
