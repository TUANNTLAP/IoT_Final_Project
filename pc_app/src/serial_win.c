#include "serial_win.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int port_num(const char *name)
{
    if (!name) return 9999;
    if ((name[0] == 'C' || name[0] == 'c') &&
        (name[1] == 'O' || name[1] == 'o') &&
        (name[2] == 'M' || name[2] == 'm')) {
        return atoi(name + 3);
    }
    return 9999;
}

static int cmp_port_name(const void *a, const void *b)
{
    const char *pa = (const char *)a;
    const char *pb = (const char *)b;
    int na = port_num(pa);
    int nb = port_num(pb);
    if (na != nb) return (na < nb) ? -1 : 1;
    return strcmp(pa, pb);
}

int serial_list_ports(char ports[][16], int max_ports)
{
    if (!ports || max_ports <= 0) return 0;

    HKEY hKey = NULL;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, "HARDWARE\\DEVICEMAP\\SERIALCOMM",
                      0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return 0;
    }

    int count = 0;
    DWORD idx = 0;
    while (count < max_ports) {
        char val_name[256];
        BYTE data[64];
        DWORD val_len = sizeof(val_name);
        DWORD data_len = sizeof(data) - 1;
        DWORD type = 0;

        LONG rc = RegEnumValueA(hKey, idx++, val_name, &val_len, NULL,
                                &type, data, &data_len);
        if (rc == ERROR_NO_MORE_ITEMS) break;
        if (rc != ERROR_SUCCESS || type != REG_SZ) continue;

        data[data_len] = '\0';
        snprintf(ports[count], 16, "%.15s", (const char *)data);
        count++;
    }

    RegCloseKey(hKey);
    if (count > 1) {
        qsort(ports, (size_t)count, 16, cmp_port_name);
    }
    return count;
}

bool serial_open(serial_port_t *sp, const char *port_name, uint32_t baudrate)
{
    if (!sp || !port_name || !port_name[0]) return false;
    memset(sp, 0, sizeof(*sp));
    sp->handle = INVALID_HANDLE_VALUE;

    char dev_path[32];
    snprintf(dev_path, sizeof(dev_path), "\\\\.\\%s", port_name);

    HANDLE h = CreateFileA(dev_path,
                           GENERIC_READ | GENERIC_WRITE,
                           0,
                           NULL,
                           OPEN_EXISTING,
                           0,
                           NULL);
    if (h == INVALID_HANDLE_VALUE) {
        return false;
    }

    SetupComm(h, 4096, 1024);

    DCB dcb;
    memset(&dcb, 0, sizeof(dcb));
    dcb.DCBlength = sizeof(dcb);
    if (!GetCommState(h, &dcb)) {
        CloseHandle(h);
        return false;
    }

    dcb.BaudRate = baudrate;
    dcb.ByteSize = 8;
    dcb.Parity = NOPARITY;
    dcb.StopBits = ONESTOPBIT;
    dcb.fBinary = TRUE;
    dcb.fParity = FALSE;
    dcb.fOutxCtsFlow = FALSE;
    dcb.fOutxDsrFlow = FALSE;
    dcb.fDsrSensitivity = FALSE;
    dcb.fOutX = FALSE;
    dcb.fInX = FALSE;
    dcb.fRtsControl = RTS_CONTROL_DISABLE;
    dcb.fDtrControl = DTR_CONTROL_ENABLE;

    if (!SetCommState(h, &dcb)) {
        CloseHandle(h);
        return false;
    }

    COMMTIMEOUTS to;
    memset(&to, 0, sizeof(to));
    to.ReadIntervalTimeout = 20;
    to.ReadTotalTimeoutMultiplier = 0;
    to.ReadTotalTimeoutConstant = 50;
    to.WriteTotalTimeoutMultiplier = 0;
    to.WriteTotalTimeoutConstant = 200;
    if (!SetCommTimeouts(h, &to)) {
        CloseHandle(h);
        return false;
    }

    PurgeComm(h, PURGE_RXCLEAR | PURGE_TXCLEAR);

    sp->handle = h;
    sp->is_open = true;
    snprintf(sp->port_name, sizeof(sp->port_name), "%s", port_name);
    sp->rx_len = 0;
    return true;
}

void serial_close(serial_port_t *sp)
{
    if (!sp) return;
    if (sp->handle != INVALID_HANDLE_VALUE && sp->handle != NULL) {
        CloseHandle(sp->handle);
    }
    sp->handle = INVALID_HANDLE_VALUE;
    sp->is_open = false;
    sp->rx_len = 0;
}

bool serial_write_all(serial_port_t *sp, const char *data, size_t len)
{
    if (!sp || !sp->is_open || sp->handle == INVALID_HANDLE_VALUE || !data) {
        return false;
    }
    size_t sent = 0;
    while (sent < len) {
        DWORD written = 0;
        if (!WriteFile(sp->handle, data + sent, (DWORD)(len - sent), &written, NULL)) {
            return false;
        }
        if (written == 0) return false;
        sent += (size_t)written;
    }
    return true;
}

static bool pop_line(serial_port_t *sp, char *line_out, size_t cap)
{
    for (size_t i = 0; i < sp->rx_len; i++) {
        if (sp->rx_buf[i] == '\n') {
            size_t line_len = i;
            if (line_len > 0 && sp->rx_buf[line_len - 1] == '\r') {
                line_len--;
            }
            size_t copy_len = (line_len < cap - 1) ? line_len : (cap - 1);
            memcpy(line_out, sp->rx_buf, copy_len);
            line_out[copy_len] = '\0';

            size_t rem = sp->rx_len - (i + 1);
            if (rem > 0) {
                memmove(sp->rx_buf, sp->rx_buf + i + 1, rem);
            }
            sp->rx_len = rem;
            return true;
        }
    }
    return false;
}

int serial_read_line(serial_port_t *sp, char *line_out, size_t cap)
{
    if (!sp || !sp->is_open || sp->handle == INVALID_HANDLE_VALUE || !line_out || cap == 0) {
        return -1;
    }

    if (pop_line(sp, line_out, cap)) {
        return 1;
    }

    char chunk[256];
    DWORD nread = 0;
    if (!ReadFile(sp->handle, chunk, sizeof(chunk), &nread, NULL)) {
        return -1;
    }
    if (nread == 0) {
        return 0;
    }

    if (sp->rx_len + (size_t)nread >= sizeof(sp->rx_buf)) {
        /* Tránh tràn đệm nếu dòng quá dài không có \n */
        sp->rx_len = 0;
    }
    memcpy(sp->rx_buf + sp->rx_len, chunk, (size_t)nread);
    sp->rx_len += (size_t)nread;

    return pop_line(sp, line_out, cap) ? 1 : 0;
}
