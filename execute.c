#include "shell.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

extern char **environ;

static void run_program(char **argv)
{
    const char *path = getenv("PATH");
    if (strchr(argv[0], '/')) {
        execve(argv[0], argv, environ);
    } else if (*argv[0]) {
        if (!path)
            path = "/bin:/usr/bin";
        int failure = ENOENT;
        for (;;) {
            size_t len = strcspn(path, ":");
            char *file = resize(NULL, len + strlen(argv[0]) + 2);
            memcpy(file, path, len);
            if (len)
                file[len] = '/';
            strcpy(file + len + (len != 0), argv[0]);
            execve(file, argv, environ);
            int err = errno;
            free(file);
            if (err != ENOENT && err != ENOTDIR)
                failure = err;
            if (!path[len])
                break;
            path += len + 1;
        }
        errno = failure;
    } else {
        errno = ENOENT;
    }
    int code = errno == ENOENT || errno == ENOTDIR ? 127 : 126;
    perror(argv[0]);
    _exit(code);
}

static int external(char **argv)
{
    fflush(NULL);
    pid_t pid = fork();
    if (pid < 0) {
        perror("fork");
        return 1;
    }
    if (!pid)
        run_program(argv);
    int status;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno == EINTR)
            continue;
        perror("waitpid");
        return 1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

int execute(Node *n, Shell *sh)
{
    if (n->kind != WORD) {
        fputs("shell: unsupported operator\n", stderr);
        return 2;
    }
    char **argv = resize(NULL, (n->count + 1) * sizeof *argv);
    size_t argc = 0;
    int status = 2;
    for (; argc < n->count; ++argc) {
        Token *token = &n->first[argc];
        if (token->kind != WORD) {
            fputs("shell: unsupported redirection\n", stderr);
            goto cleanup;
        }
        argv[argc] = expand(token->raw, sh->status);
        if (!argv[argc]) {
            fputs("shell: bad substitution\n", stderr);
            goto cleanup;
        }
    }
    argv[argc] = NULL;
    status = builtin(argv, sh);
    if (status < 0)
        status = external(argv);
cleanup:
    while (argc)
        free(argv[--argc]);
    free(argv);
    return status;
}
