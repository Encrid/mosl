/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#ifndef MOSL_OS_COMMON_H
    #define MOSL_OS_COMMON_H

    #include <stdint.h>
    #include <stdio.h>

    #include "os.h"

constexpr int OS_AGAIN = 3;
constexpr uint32_t OS_FILE_FLAGS = OS_FILE_EXECUTABLE | OS_FILE_DURABLE;
constexpr uint32_t OS_MOVE_FLAGS = OS_MOVE_DURABLE;
constexpr size_t OS_PROCESS_BYTES = 65536;

struct os_lock {
    int file;
};

bool os_is_folder_kind(uint32_t kind);

uint64_t os_get_deadline(uint64_t nanos);

char *os_read_stream(FILE *file, size_t size, char **kept, size_t *len);

bool os_is_within(const char *name, uint32_t depth);

void os_set_loopback(void *address);

int os_get_port(const void *port);

void os_set_port(void *port, uint16_t value);

#endif
