/***************************************************************************//**
 * @file app.h
 * @brief Giao diện ứng dụng (giữ nguyên như project Bluetooth - SoC Empty).
 ******************************************************************************/
#ifndef APP_H
#define APP_H

/** Khởi tạo ứng dụng - main.c gọi một lần sau sl_system_init(). */
void app_init(void);

/** Tác vụ ứng dụng - main.c gọi liên tục trong vòng lặp chính. */
void app_process_action(void);

#endif // APP_H
