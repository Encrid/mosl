/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/

#ifndef SOCKETS_H
    #define SOCKETS_H

    #include "os.h"

constexpr uint64_t WAIT_NANOS = 3'000'000'000;
constexpr uint64_t SHORT_NANOS = 20'000'000;
static const os_address_t LOOPBACK = { .ip = {127, 0, 0, 1} };

int sockets_udp_pair(char **words);

int sockets_udp_alone(char **words);

int sockets_tcp_pair(char **words);

int sockets_tcp_nobody(char **words);

int sockets_tcp_fill(char **words);

#endif
