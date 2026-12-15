/*
** Copyright (C) 2026 Enkrid
**
** Under the GNU Affero General Public License, version 3 only: see license.
*/
#include <stddef.h>

#include "os.h"

static void (*const EACH[])(void) = {
    (void (*)(void))os_reserve, (void (*)(void))os_commit,
    (void (*)(void))os_release, (void (*)(void))os_lib_open,
    (void (*)(void))os_lib_get_symbol, (void (*)(void))os_lib_close,
    (void (*)(void))os_lib_pin, (void (*)(void))os_thread_start,
    (void (*)(void))os_thread_join, (void (*)(void))os_thread_stack_left,
    (void (*)(void))os_get_thread_id, (void (*)(void))os_get_now,
    (void (*)(void))os_mutex_create, (void (*)(void))os_mutex_free,
    (void (*)(void))os_mutex_lock, (void (*)(void))os_mutex_unlock,
    (void (*)(void))os_event_create, (void (*)(void))os_event_free,
    (void (*)(void))os_event_set, (void (*)(void))os_event_wait,
    (void (*)(void))os_folder_set, (void (*)(void))os_folder_make,
    (void (*)(void))os_folder_open, (void (*)(void))os_folder_read_entry,
    (void (*)(void))os_folder_read_file, (void (*)(void))os_folder_entry_size,
    (void (*)(void))os_folder_close, (void (*)(void))os_watch_start,
    (void (*)(void))os_watch_take, (void (*)(void))os_watch_stop,
    (void (*)(void))os_path_whole, (void (*)(void))os_lock,
    (void (*)(void))os_unlock, (void (*)(void))os_signal_catch,
    (void (*)(void))os_signal_is_caught, (void (*)(void))os_process_start,
    (void (*)(void))os_process_write, (void (*)(void))os_process_close,
    (void (*)(void))os_process_read, (void (*)(void))os_process_signal,
    (void (*)(void))os_process_kill, (void (*)(void))os_process_wait,
    (void (*)(void))os_process_free, (void (*)(void))os_file_write,
    (void (*)(void))os_path_entry, (void (*)(void))os_path_move,
    (void (*)(void))os_path_remove, (void (*)(void))os_link_make,
    (void (*)(void))os_file_link, (void (*)(void))os_get_file_info,
    (void (*)(void))os_env_get, (void (*)(void))os_path_find,
    (void (*)(void))os_folder_base, (void (*)(void))os_get_program_path,
    (void (*)(void))os_output_write, (void (*)(void))os_get_free_port,
    (void (*)(void))os_udp_open, (void (*)(void))os_udp_send,
    (void (*)(void))os_udp_receive, (void (*)(void))os_tcp_listen,
    (void (*)(void))os_tcp_accept, (void (*)(void))os_tcp_connect,
    (void (*)(void))os_tcp_wait_connect, (void (*)(void))os_tcp_read,
    (void (*)(void))os_tcp_write, (void (*)(void))os_socket_wait,
    (void (*)(void))os_socket_get_address, (void (*)(void))os_socket_close,
    (void (*)(void))os_get_processor_count
};

#if defined(_WIN32)
__declspec(dllexport)
#else
[[gnu::visibility("default")]]
#endif
size_t exports_count(void)
{
    size_t count = 0;

    for (size_t i = 0; i < sizeof(EACH) / sizeof(EACH[0]); i++)
        count += EACH[i] != nullptr;
    return (count);
}
