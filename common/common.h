/* common.h - exit codes, error output, line framing and integer parsing.
   Used by both programs (parent and child). */
#ifndef LAB2_COMMON_H
#define LAB2_COMMON_H

#include <stddef.h>

/* Exit codes of both programs; the child's code is returned by the parent. */
enum {
    EXIT_OK      = 0,
    EXIT_USAGE   = 2,    /* bad command line, no file name, bad input      */
    EXIT_FILE    = 3,    /* child: cannot open the result file             */
    EXIT_READ    = 4,    /* read error                                     */
    EXIT_WRITE   = 5,    /* write error or broken pipe                     */
    EXIT_PIPE    = 6,    /* cannot create a pipe                           */
    EXIT_FORK    = 7,    /* cannot start the child process                 */
    EXIT_EXEC    = 127,  /* cannot execute the child program (shell value) */
    EXIT_SIGNAL  = 130   /* interrupted from the keyboard: 128 + SIGINT    */
};

#define LINE_CAPACITY 1024

/* Buffered reader of text lines: one read() per block, one line per call. */
typedef struct {
    int    fd;
    char   buffer[4096];
    size_t position;
    size_t length;
} line_reader;

typedef enum {
    LINE_OK       =  1,  /* a line is read, '\n' is not included */
    LINE_EOF      =  0,  /* read() returned 0: no more data      */
    LINE_ERROR    = -1,  /* read error, errno is set             */
    LINE_TOO_LONG = -2   /* line does not fit, the rest is dropped */
} line_status;

void        line_reader_init(line_reader* reader, int fd);
line_status line_reader_next(line_reader* reader, char* out, size_t capacity);

/* write() may write fewer bytes than asked; both calls finish the job.
   Errors (including EPIPE) are returned to the caller. */
int  write_all(int fd, const char* data, size_t size);
int  write_text(int fd, const char* text);

/* Prints "context: system error text" to the standard error. */
void print_error(const char* context);

/* Parses a line "int int int" and returns their sum in long long.
   0 - the line holds at least one number, -1 - wrong format. */
int parse_int_line(const char* line, long long* sum, int* count);

#endif
