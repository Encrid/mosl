/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <string.h>

#include "rows.h"
#include "sockets.h"

static int run(int count, char **words)
{
    if (count < 2)
        return (2);
    if (!strcmp(words[1], "udp"))
        return (sockets_udp_pair(words));
    if (!strcmp(words[1], "tcp"))
        return (sockets_tcp_pair(words));
    if (!strcmp(words[1], "fill"))
        return (sockets_tcp_fill(words));
    if (!strcmp(words[1], "nobody"))
        return (sockets_tcp_nobody(words));
    if (count > 2)
        return (sockets_udp_alone(words));
    return (2);
}

int main(int argc, char **argv)
{
    return (argc > 1 ? run(argc, argv) : rows_run(run));
}
