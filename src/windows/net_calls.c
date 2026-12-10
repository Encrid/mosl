/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stdlib.h>

#include "os_net.h"

static const char *const NAMES[NET_CALLS] = {
    "WSAStartup", "WSACleanup", "WSAGetLastError", "WSASetLastError",
    "socket", "closesocket", "bind", "getsockname", "ioctlsocket", "WSAIoctl",
    "sendto", "recvfrom", "listen", "accept", "connect", "send", "recv",
    "select", "getsockopt"
};

static bool load_calls(os_socket_t *s)
{
    for (size_t i = 0; i < NET_CALLS; i++) {
        s->calls[i] = (void *)GetProcAddress(s->library, NAMES[i]);
        if (!s->calls[i])
            return (false);
    }
    return (true);
}

os_socket_t *os_net_start(void)
{
    os_socket_t *s = calloc(1, sizeof(*s));
    WSADATA data = {};

    if (!s)
        return (nullptr);
    s->handle = INVALID_SOCKET;
    s->library = LoadLibraryW(L"ws2_32.dll");
    if (s->library && load_calls(s))
        s->started = !NET_CALL(s, startup_t, NET_STARTUP)(MAKEWORD(2, 2),
            &data);
    if (s->started)
        return (s);
    os_net_end(s);
    return (nullptr);
}

void os_net_end(os_socket_t *s)
{
    if (s->handle != INVALID_SOCKET)
        NET_CALL(s, close_t, NET_CLOSE)(s->handle);
    if (s->started)
        NET_CALL(s, cleanup_t, NET_CLEANUP)();
    if (s->library)
        FreeLibrary(s->library);
    free(s);
}

int os_net_get_error(const os_socket_t *s)
{
    int error = NET_CALL(s, last_error_t, NET_ERROR)();

    NET_CALL(s, set_error_t, NET_SET_ERROR)(0);
    return (error);
}
