#ifndef PC_SERIAL_WIN_H
#define PC_SERIAL_WIN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <windows.h>

typedef struct {
    HANDLE handle;
    bool   is_open;
    char   port_name[16];
    char   rx_buf[2048];
    size_t rx_len;
} serial_port_t;

int serial_list_ports(char ports[][16], int max_ports);
bool serial_open(serial_port_t *sp, const char *port_name, uint32_t baudrate);
void serial_close(serial_port_t *sp);
bool serial_write_all(serial_port_t *sp, const char *data, size_t len);

/* Trả về: 1 nếu đọc được 1 dòng (không kèm \r\n), 0 nếu timeout, -1 nếu lỗi/mất kết nối. */
int serial_read_line(serial_port_t *sp, char *line_out, size_t cap);

#endif
