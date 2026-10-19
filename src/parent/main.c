/* parent program.
   Reads the result file name and the commands "int int int" from the
   console, sends every command to the child through pipe1 (the child reads
   them from its standard input) and reads the child's answers from pipe2.
   The result file name is passed to the child as its first argument. */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "common/common.h"
#include "os/os.h"

#define PATH_CAPACITY 4096

static int is_blank(const char* line)
{
    for (const char* symbol = line; *symbol != '\0'; ++symbol) {
        if (*symbol != ' ' && *symbol != '\t') {
            return 0;
        }
    }
    return 1;
}

static int is_exit_command(const char* line)
{
    return strcmp(line, "exit") == 0 || strcmp(line, "quit") == 0;
}

/* Reads one line; after Ctrl+C the read is not repeated so that the main
   loop can finish the session instead of blocking again. */
static line_status read_line(line_reader* reader, char* out)
{
    line_status status = LINE_ERROR;
    do {
        status = line_reader_next(reader, out, LINE_CAPACITY);
    } while (status == LINE_ERROR && errno == EINTR && !os_interrupted());
    return status;
}

static int send_line(int fd, const char* text)
{
    return write_text(fd, text);
}

int main(int argc, char** argv)
{
    (void)argc;
    (void)argv;

    os_init();

    /* The course requires the PID/TID of every process in the console:
       the line proves that the parent is a separate process. */
    {
        char      hello[128];
        const int length = snprintf(hello, sizeof(hello), "parent: pid=%lld tid=%lld\n",
                                    os_process_id(), os_thread_id());
        (void)write_all(STDERR_FILENO, hello, (size_t)length);
    }

    line_reader input;
    line_reader_init(&input, STDIN_FILENO);

    char file_name[PATH_CAPACITY];
    write_text(STDERR_FILENO, "result file name: ");
    line_status status = read_line(&input, file_name);
    if (status != LINE_OK || file_name[0] == '\0') {
        write_text(STDERR_FILENO, "no result file name given\n");
        return EXIT_USAGE;
    }

    os_pipe commands;
    os_pipe answers_pipe;
    if (os_pipe_create(&commands) < 0 || os_pipe_create(&answers_pipe) < 0) {
        print_error("pipe2");
        return EXIT_PIPE;
    }

    char child_program[PATH_CAPACITY];
    os_child_path(argv[0], child_program, sizeof(child_program));

    const int child = os_child_start(child_program, file_name, &commands, &answers_pipe);
    if (child < 0) {
        print_error("fork");
        return EXIT_FORK;
    }

    /* Close the pipe ends the parent does not use: otherwise the pipes
       never report EOF or EPIPE. */
    os_pipe_close(&commands.read_end);
    os_pipe_close(&answers_pipe.write_end);

    line_reader answers;
    line_reader_init(&answers, answers_pipe.read_end);

    char line[LINE_CAPACITY];
    char answer[LINE_CAPACITY];
    int  exit_code = EXIT_OK;

    /* Handshake: the child reports READY after it opens the result file.
       A FATAL message here means the child is not able to work at all; its
       exit code is taken from waitpid() below. */
    int running = 0;
    if (read_line(&answers, answer) == LINE_OK) {
        send_line(STDOUT_FILENO, answer);
        send_line(STDOUT_FILENO, "\n");
        running = strncmp(answer, "READY", 5) == 0;
        if (!running && strncmp(answer, "FATAL", 5) != 0) {
            write_text(STDERR_FILENO, "unexpected reply from the child\n");
        }
    } else {
        write_text(STDERR_FILENO, "child is not ready\n");
    }

    while (running) {
        if (os_interrupted()) {
            break;
        }
        write_text(STDERR_FILENO, "> ");

        status = read_line(&input, line);
        if (status == LINE_ERROR && errno == EINTR) {
            break;                              /* Ctrl+C: finish the session */
        }
        if (status == LINE_EOF) {
            break;                              /* Ctrl+D: end of the commands */
        }
        if (status == LINE_ERROR) {
            write_text(STDERR_FILENO, "cannot read the command\n");
            exit_code = EXIT_READ;
            break;
        }
        if (status == LINE_TOO_LONG) {
            write_text(STDERR_FILENO, "line is too long: command is not sent\n");
            continue;
        }
        if (is_blank(line)) {
            write_text(STDERR_FILENO, "empty line: command is not sent\n");
            continue;
        }
        if (is_exit_command(line)) {
            break;
        }

        if (send_line(commands.write_end, line) < 0 ||
            send_line(commands.write_end, "\n") < 0) {
            write_text(STDERR_FILENO, "broken pipe: the child does not read pipe1\n");
            exit_code = EXIT_WRITE;
            break;
        }

        if (read_line(&answers, answer) != LINE_OK) {
            write_text(STDERR_FILENO, "the child stopped without replying to the command\n");
            exit_code = EXIT_WRITE;
            break;
        }
        send_line(STDOUT_FILENO, answer);
        send_line(STDOUT_FILENO, "\n");

        if (strncmp(answer, "FATAL", 5) == 0) {
            break;                              /* the code is taken below */
        }
    }

    /* End of the session: close pipe1 (the child sees EOF), read the rest
       of the answers, take the exit status. waitpid() is called on every
       path, so no zombie process is left. */
    os_pipe_close(&commands.write_end);
    while (read_line(&answers, answer) == LINE_OK) {
        send_line(STDOUT_FILENO, answer);
        send_line(STDOUT_FILENO, "\n");
    }
    os_pipe_close(&answers_pipe.read_end);

    os_status child_status;
    if (os_child_wait(child, &child_status) < 0) {
        print_error("waitpid");
        return (exit_code != EXIT_OK) ? exit_code : EXIT_FORK;
    }

    if (child_status.signaled) {
        char      message[64];
        const int length = snprintf(message, sizeof(message),
                                    "the child was terminated by signal %d\n",
                                    child_status.signal);
        (void)write_all(STDERR_FILENO, message, (size_t)length);
        exit_code = 128 + child_status.signal;
    } else if (child_status.exited && child_status.code != 0 && exit_code == EXIT_OK) {
        exit_code = child_status.code;
    }

    if (os_interrupted()) {
        exit_code = EXIT_SIGNAL;
    }
    return exit_code;
}
