#include "common.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int fill_buffer(line_reader* reader)
{
    const ssize_t size = read(reader->fd, reader->buffer, sizeof(reader->buffer));
    if (size <= 0) {
        return (int)size;
    }
    reader->position = 0;
    reader->length   = (size_t)size;
    return 1;
}

void line_reader_init(line_reader* reader, int fd)
{
    reader->fd       = fd;
    reader->position = 0;
    reader->length   = 0;
}

/* A pipe carries a byte stream without message borders, so both programs
   agree on lines: every message ends with '\n'. If read() is interrupted by
   a signal, the error is returned as is: the caller decides whether to
   repeat the read or to finish the session. */
line_status line_reader_next(line_reader* reader, char* out, size_t capacity)
{
    size_t length   = 0;
    int    too_long = 0;

    for (;;) {
        if (reader->position == reader->length) {
            const int filled = fill_buffer(reader);
            if (filled < 0) {
                return LINE_ERROR;
            }
            if (filled == 0) {
                out[length] = '\0';
                return (length > 0) ? LINE_OK : LINE_EOF;
            }
        }
        while (reader->position < reader->length) {
            const char symbol = reader->buffer[reader->position++];
            if (symbol == '\n') {
                out[length] = '\0';
                return too_long ? LINE_TOO_LONG : LINE_OK;
            }
            if (length + 1 < capacity) {
                out[length++] = symbol;
            } else {
                too_long = 1;
            }
        }
    }
}

int write_all(int fd, const char* data, size_t size)
{
    while (size > 0) {
        const ssize_t written = write(fd, data, size);
        if (written < 0) {
            if (errno == EINTR) {
                continue;               /* interrupted by a signal: repeat */
            }
            return -1;
        }
        data += written;
        size -= (size_t)written;
    }
    return 0;
}

int write_text(int fd, const char* text)
{
    return write_all(fd, text, strlen(text));
}

void print_error(const char* context)
{
    char      message[256];
    const int length = snprintf(message, sizeof(message), "%s: %s\n", context, strerror(errno));
    if (length > 0) {
        /* An error of the error report itself cannot be reported anywhere. */
        (void)write_all(STDERR_FILENO, message, (size_t)length);
    }
}

/* strtol() checks the token, the range check keeps every number inside int,
   the sum is accumulated in long long: the count of numbers is arbitrary. */
int parse_int_line(const char* line, long long* sum, int* count)
{
    const char* cursor = line;
    long long   total  = 0;
    int         numbers = 0;

    while (*cursor != '\0') {
        while (*cursor == ' ' || *cursor == '\t') {
            ++cursor;
        }
        if (*cursor == '\0') {
            break;
        }

        errno = 0;
        char*      end   = NULL;
        const long value = strtol(cursor, &end, 10);
        if (end == cursor || errno == ERANGE || value < INT_MIN || value > INT_MAX) {
            return -1;
        }

        total += value;
        ++numbers;
        cursor = end;
    }

    if (numbers == 0) {
        return -1;
    }
    *sum   = total;
    *count = numbers;
    return 0;
}
