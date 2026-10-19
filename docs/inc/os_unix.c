#include "os.h"

#include "common/common.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

const int OS_INVALID_FD = -1;

static volatile sig_atomic_t interrupt_count = 0;

/* An async-signal-safe handler: it only raises a flag. The flag is checked
   by the main loop, and blocking calls return EINTR because the handler is
   installed without SA_RESTART. */
static void interrupt_handler(int number)
{
    (void)number;
    ++interrupt_count;
}

void os_init(void)
{
    /* Writing to a pipe without a reader must return EPIPE instead of
       killing the process with the SIGPIPE signal. */
    signal(SIGPIPE, SIG_IGN);

    struct sigaction action;
    memset(&action, 0, sizeof(action));
    action.sa_handler = interrupt_handler;
    sigemptyset(&action.sa_mask);
    sigaction(SIGINT,  &action, NULL);
    sigaction(SIGTERM, &action, NULL);
}

int os_interrupted(void)
{
    return interrupt_count != 0;
}

long long os_process_id(void)
{
    return (long long)getpid();
}

/* getpid() identifies the process, gettid() - the thread. Both programs are
   single-threaded, so the values are equal, but the pair proves that the
   two working processes are different (a course requirement). */
long long os_thread_id(void)
{
    return (long long)syscall(SYS_gettid);
}

long long os_parent_id(void)
{
    return (long long)getppid();
}

int os_pipe_create(os_pipe* ends)
{
    int descriptors[2];
    /* pipe2() creates the pipe and marks both ends close-on-exec: the ends
       not used by the child disappear in exec() by themselves. */
    if (pipe2(descriptors, O_CLOEXEC) < 0) {
        return -1;
    }
    ends->read_end  = descriptors[0];
    ends->write_end = descriptors[1];
    return 0;
}

int os_close(int fd)
{
    return close(fd);
}

void os_pipe_close(int* fd)
{
    if (*fd != OS_INVALID_FD) {
        /* A close error of a pipe end is not actionable: the date is
           already in the kernel buffer and the reader sees EOF/EPIPE. */
        (void)close(*fd);
        *fd = OS_INVALID_FD;
    }
}

int os_open_write(const char* path)
{
    return open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
}

int os_child_start(const char* program, const char* argument,
                   const os_pipe* commands, const os_pipe* replies)
{
    const pid_t child = fork();
    if (child < 0) {
        return -1;
    }
    if (child > 0) {
        return (int)child;              /* parent */
    }

    /* Child: between fork() and exec() only async-signal-safe calls are
       allowed, so messages go through write() and the process ends with
       _exit(). The ends the child does not use stay open until exec() and
       are closed by the kernel because of O_CLOEXEC. */
    if (dup2(commands->read_end, STDIN_FILENO) < 0 ||
        dup2(replies->write_end, STDOUT_FILENO) < 0) {
        static const char message[] = "child: dup2 failed: cannot attach pipes\n";
        (void)write(STDERR_FILENO, message, sizeof(message) - 1);
        _exit(EXIT_FORK);
    }

    execl(program, "child", argument, (char*)NULL);
    {
        static const char message[] = "child: exec failed: cannot start the child program\n";
        (void)write(STDERR_FILENO, message, sizeof(message) - 1);
        _exit(EXIT_EXEC);
    }
}

int os_child_wait(int child, os_status* status)
{
    int   raw    = 0;
    pid_t result = -1;

    do {
        result = waitpid(child, &raw, 0);
    } while (result < 0 && errno == EINTR);

    if (result != child) {
        return -1;
    }

    status->exited   = WIFEXITED(raw)   ? 1 : 0;
    status->signaled = WIFSIGNALED(raw) ? 1 : 0;
    status->code     = status->exited   ? WEXITSTATUS(raw) : -1;
    status->signal   = status->signaled ? WTERMSIG(raw)     : 0;
    return 0;
}

void os_child_path(const char* argv0, char* out, size_t capacity)
{
    char directory[4096];

    /* /proc/self/exe points to the running program, so the child program
       is found next to the parent no matter where it was started from. */
    const ssize_t length = readlink("/proc/self/exe", directory, sizeof(directory) - 1);
    if (length > 0) {
        directory[length] = '\0';
        char* slash = strrchr(directory, '/');
        if (slash != NULL) {
            slash[1] = '\0';
            snprintf(out, capacity, "%schild", directory);
            return;
        }
    }

    (void)argv0;
    snprintf(out, capacity, "child");
}
