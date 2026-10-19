/* os.h - the only platform-dependent part of the lab: pipes, starting and
   waiting for a process, opening a file, signals (POSIX implementation in
   os_unix.c). Functions return -1 and set errno on failure. */
#ifndef LAB2_OS_H
#define LAB2_OS_H

#include <stddef.h>

extern const int OS_INVALID_FD;   /* a descriptor that is not open (-1) */

typedef struct {
    int read_end;
    int write_end;
} os_pipe;

typedef struct {
    int exited;    /* child exited itself: code is valid             */
    int signaled;  /* child was terminated by a signal: signal valid */
    int code;      /* exit code                                      */
    int signal;    /* signal number                                  */
} os_status;

void      os_init(void);            /* SIGPIPE off, Ctrl+C handler      */
int       os_interrupted(void);     /* 1 after SIGINT/SIGTERM           */
long long os_process_id(void);
long long os_thread_id(void);
long long os_parent_id(void);

int  os_pipe_create(os_pipe* ends); /* pipe2() with O_CLOEXEC           */
void os_pipe_close(int* fd);        /* closes the descriptor and forgets it */
int  os_close(int fd);              /* close(); the result is returned  */

int  os_open_write(const char* path);   /* create/truncate for writing  */

/* fork() + dup2() of the pipe ends + exec() of the child program.
   Returns the child pid, or -1 in the parent, -1 with errno = 0 inside
   the child (the child prints the reason itself and exits). */
int os_child_start(const char* program, const char* argument,
                   const os_pipe* commands, const os_pipe* replies);

/* waitpid() with EINTR retry and status decoding (WIFEXITED/WIFSIGNALED). */
int os_child_wait(int child, os_status* status);

/* Full path of the child program next to the running executable. */
void os_child_path(const char* argv0, char* out, size_t capacity);

#endif
