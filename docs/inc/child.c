/* child program.
   Reads commands from the standard input (pipe1 is attached to it by the
   parent), counts the sum of int numbers in every command, writes the sums
   to the result file created by itself (first program argument) and sends
   answers to the parent through the standard output (pipe2). */
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "common/common.h"
#include "os/os.h"

/* Sends one protocol line to the parent. A negative result means the
   parent has closed pipe2 and the answers have nowhere to go. */
static int send_line(const char* format, ...)
{
    char    message[LINE_CAPACITY];
    va_list args;

    va_start(args, format);
    const int length = vsnprintf(message, sizeof(message), format, args);
    va_end(args);
    if (length < 0) {
        return -1;
    }
    return write_text(STDOUT_FILENO, message);
}

int main(int argc, char** argv)
{
    if (argc < 2) {
        write_text(STDERR_FILENO, "usage: child <result file>\n");
        return EXIT_USAGE;
    }

    os_init();

    /* PID/TID of the child and the PID of its parent (see the parent). */
    {
        char      hello[160];
        const int length = snprintf(hello, sizeof(hello),
                                    "child: pid=%lld tid=%lld ppid=%lld\n",
                                    os_process_id(), os_thread_id(), os_parent_id());
        (void)write_all(STDERR_FILENO, hello, (size_t)length);
    }

    const int result_file = os_open_write(argv[1]);
    if (result_file < 0) {
        send_line("FATAL %d %s\n", EXIT_FILE, strerror(errno));
        return EXIT_FILE;
    }
    send_line("READY %lld\n", os_process_id());

    line_reader input;
    line_reader_init(&input, STDIN_FILENO);

    char      line[LINE_CAPACITY];
    long long total    = 0;
    long      commands = 0;

    for (;;) {
        const line_status status = line_reader_next(&input, line, sizeof(line));

        if (status == LINE_EOF) {
            break;                              /* the parent closed pipe1 */
        }
        if (status == LINE_ERROR) {
            if (errno == EINTR) {
                break;                          /* Ctrl+C: finish the session */
            }
            send_line("FATAL %d %s\n", EXIT_READ, strerror(errno));
            (void)os_close(result_file);
            return EXIT_READ;
        }
        if (status == LINE_TOO_LONG) {
            send_line("ERR line is longer than %d characters\n", LINE_CAPACITY - 1);
            continue;
        }

        long long sum   = 0;
        int       count = 0;
        /* Every accepted line gets exactly one answer, otherwise the parent
           would wait for a reply that never comes. */
        if (parse_int_line(line, &sum, &count) < 0) {
            send_line("ERR line \"%s\" is not a set of int numbers\n", line);
            continue;
        }

        char      number[32];
        const int length = snprintf(number, sizeof(number), "%lld\n", sum);
        if (write_all(result_file, number, (size_t)length) < 0) {
            send_line("FATAL %d %s\n", EXIT_WRITE, strerror(errno));
            (void)os_close(result_file);
            return EXIT_WRITE;
        }

        total += sum;
        ++commands;

        if (send_line("SUM %lld %d\n", sum, count) < 0) {
            (void)os_close(result_file);        /* the parent is gone */
            return EXIT_WRITE;
        }
    }

    send_line("BYE %lld %ld\n", total, commands);
    if (os_close(result_file) < 0) {
        send_line("FATAL %d %s\n", EXIT_WRITE, strerror(errno));
        return EXIT_WRITE;
    }
    return EXIT_OK;
}
