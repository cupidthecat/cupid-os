/**
 * @file serial.h
 * @brief Read COM1 input and write serial diagnostics.
 *
 * The kernel can filter timestamped messages by level and dump buffered
 * lines to the display. Emergency writes bypass the big kernel lock.
 */

#ifndef SERIAL_H
#define SERIAL_H

#include "types.h"

/* COM1 base port */
#define SERIAL_COM1 0x3F8

/* Log levels */
typedef enum {
    LOG_DEBUG = 0,
    LOG_INFO  = 1,
    LOG_WARN  = 2,
    LOG_ERROR = 3,
    LOG_PANIC = 4
} log_level_t;

/* In-memory log buffer settings */
#define LOG_LINE_MAX   120
#define LOG_BUFFER_LINES 100

/* Initialize serial port (COM1, 115200 baud, 8N1) */
void serial_init(void);

/* Write single character to serial */
void serial_write_char(char c);

/* Non-blocking COM1 RX. 1 if a byte waits, 0 otherwise. */
int serial_has_rx(void);

/* Read one byte from COM1. Returns -1 if nothing waiting. */
int serial_read_char(void);

/* Write null-terminated string to serial */
void serial_write_string(const char *str);

/* Fatal-only raw writes: never acquire BKL; UART readiness still polls.
 * The caller accepts possible interleaving with other serial output. */
void serial_write_char_emergency(char c);
void serial_write_string_emergency(const char *str);

/* Formatted serial output, including space and zero widths for d, u, and x. */
void serial_printf(const char *fmt, ...);

/* Timestamped log with the same integer width rules as serial_printf. */
void klog(log_level_t level, const char *fmt, ...);

/* Set minimum log level */
void set_log_level(log_level_t level);

/* Get current log level name */
const char *get_log_level_name(void);

/* Dump in-memory log buffer to VGA */
void print_log_buffer(void);

/* Convenience macros */
#define KDEBUG(fmt, ...) klog(LOG_DEBUG, "[DEBUG] " fmt, ##__VA_ARGS__)
#define KINFO(fmt, ...)  klog(LOG_INFO,  "[INFO]  " fmt, ##__VA_ARGS__)
#define KWARN(fmt, ...)  klog(LOG_WARN,  "[WARN]  " fmt, ##__VA_ARGS__)
#define KERROR(fmt, ...) klog(LOG_ERROR, "[ERROR] " fmt, ##__VA_ARGS__)

#endif
