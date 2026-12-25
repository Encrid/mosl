/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <errno.h>
#include <poll.h>
#include <unistd.h>

#include "os_types.h"

bool os_has_room(int fd, uint64_t nanos)
{
    struct pollfd room = {.fd = fd, .events = POLLOUT};
    uint64_t deadline = os_get_deadline(nanos);
    int ready = -1;

    do {
        ready = poll(&room, 1, os_get_wait(deadline));
    } while (ready < 0 && errno == EINTR);
    return (ready > 0 && !(room.revents & POLLNVAL));
}

int os_output_write(const char *bytes, size_t len)
{
    return (os_write_all(STDOUT_FILENO, -1, bytes, len));
}
