#include "shell.h"
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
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

static int wait_for(pid_t pid)
{
    int status;
    while (waitpid(pid, &status, 0) < 0) {
        if (errno == EINTR)
            continue;
        perror("waitpid");
        return 1;
    }
    return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
}

static int redirect(Kind kind, const char *path)
{
    int target = kind == INPUT ? STDIN_FILENO : STDOUT_FILENO;
    int flags = kind == INPUT ? O_RDONLY :
        O_WRONLY | O_CREAT | (kind == APPEND ? O_APPEND : O_TRUNC);
    int fd = open(path, flags, 0666);
    if (fd < 0) {
        perror(path);
        return -1;
    }
    if (fd == target)
        return 0;
    int result = dup2(fd, target);
    if (result < 0)
        perror("dup2");
    close(fd);
    return result;
}

static int launch(Node *root, Shell *sh, int background, char **args);

// Standalone builtins run in the shell. A pipeline stage already has a child.
static int command(Node *n, Shell *sh, int child)
{
    char **argv = resize(NULL, (n->count + 1) * sizeof *argv);
    size_t argc = 0;
    int saved[2] = {-1, -1};
    int status = 1;
    fflush(NULL);
    for (size_t i = 0; i < n->count; ++i) {
        Kind kind = n->first[i].kind;
        if (kind != WORD)
            ++i;
        char *word = expand(n->first[i].raw, sh->status);
        if (!word) {
            fputs("shell: bad substitution\n", stderr);
            status = 2;
            goto cleanup;
        }
        if (kind == WORD) {
            argv[argc++] = word;
            continue;
        }
        int target = kind == INPUT ? STDIN_FILENO : STDOUT_FILENO;
        if (!child && saved[target] < 0) {
            saved[target] = fcntl(target, F_DUPFD_CLOEXEC, 3);
            if (saved[target] < 0) {
                perror("fcntl");
                free(word);
                goto cleanup;
            }
        }
        int result = redirect(kind, word);
        free(word);
        if (result < 0)
            goto cleanup;
    }
    argv[argc] = NULL;
    status = argc ? builtin(argv, sh) : 0;
    if (status < 0) {
        if (child)
            run_program(argv);
        status = launch(n, sh, 0, argv);
    }
cleanup:
    fflush(NULL);
    for (int fd = 0; fd < 2; ++fd) {
        if (saved[fd] >= 0) {
            if (dup2(saved[fd], fd) < 0) {
                perror("restore descriptor");
                status = 1;
            }
            close(saved[fd]);
        }
    }
    while (argc)
        free(argv[--argc]);
    free(argv);
    return status;
}

static int launch(Node *root, Shell *sh, int background, char **args)
{
    // Keep children behind a pipe until the whole group owns its terminal.
    int gate[2];
    if (pipe(gate) < 0) {
        perror("pipe");
        return 1;
    }
    Node *first = root;
    while (first->kind != WORD)
        first = first->left;
    const char *name = args ? args[0] : first->first->raw;
    // The parser builds a left-associative tree. Flatten it in execution order.
    size_t count = 1;
    for (Node *n = root; n->kind == PIPE; n = n->left)
        ++count;
    Node **stages = resize(NULL, count * sizeof *stages);
    pid_t *pids = resize(NULL, count * sizeof *pids);
    for (size_t i = count - 1; i > 0; --i) {
        stages[i] = root->right;
        root = root->left;
    }
    stages[0] = root;

    int input = -1;
    size_t started = 0;
    fflush(NULL);
    for (; started < count; ++started) {
        int next[2] = {-1, -1};
        if (started + 1 < count && pipe(next) < 0) {
            perror("pipe");
            break;
        }
        pid_t pid = fork();
        if (!pid) {
            close(gate[1]);
            if (!sh->worker)
                child_setup(started ? pids[0] : 0);
            char byte;
            while (read(gate[0], &byte, 1) < 0 && errno == EINTR) {}
            close(gate[0]);
            if (background && !started && !isatty(STDIN_FILENO) &&
                redirect(INPUT, "/dev/null") < 0)
                _exit(1);
            if (args)
                run_program(args);
            if (stages[started]->kind != WORD) {
                sh->worker = 1;
                _exit(execute(stages[started], sh));
            }
            if (next[0] >= 0)
                close(next[0]);
            if ((input >= 0 && dup2(input, STDIN_FILENO) < 0) ||
                (next[1] >= 0 && dup2(next[1], STDOUT_FILENO) < 0)) {
                perror("dup2");
                _exit(1);
            }
            if (input >= 0)
                close(input);
            if (next[1] >= 0)
                close(next[1]);
            _exit(command(stages[started], sh, 1));
        }
        if (pid < 0) {
            perror("fork");
            if (next[0] >= 0) {
                close(next[0]);
                close(next[1]);
            }
            break;
        }
        pids[started] = pid;
        if (!sh->worker && setpgid(pid, pids[0]) < 0) {
            perror("setpgid");
            kill(pid, SIGKILL);
            wait_for(pid);
            if (next[0] >= 0) {
                close(next[0]);
                close(next[1]);
            }
            break;
        }
        if (input >= 0)
            close(input);
        if (next[1] >= 0)
            close(next[1]);
        input = next[0];
    }
    if (input >= 0)
        close(input);
    free(stages);
    close(gate[0]);
    if (started == count && !sh->worker)
        return track(pids, count, name, background, gate[1]);
    close(gate[1]);
    if (started != count)
        for (size_t i = 0; i < started; ++i)
            kill(pids[i], SIGKILL);

    int status = 1;
    for (size_t i = 0; i < started; ++i)
        status = wait_for(pids[i]);
    free(pids);
    return started == count ? status : 1;
}

int execute(Node *n, Shell *sh)
{
    switch (n->kind) {
    case WORD:
        return command(n, sh, 0);
    case PIPE:
        return launch(n, sh, 0, NULL);
    case BACKGROUND:
        return launch(n->left, sh, 1, NULL);
    case SEMI:
    case AND:
    case OR:
        sh->status = execute(n->left, sh);
        if (sh->exiting || (n->kind == AND && sh->status != 0) ||
            (n->kind == OR && sh->status == 0))
            return sh->status;
        return execute(n->right, sh);
    default:
        return 2;
    }
}
