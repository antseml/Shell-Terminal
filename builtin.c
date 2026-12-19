#include "shell.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int export_vars(char **args)
{
    int status = 0;
    for (; *args; ++args) {
        char *eq = strchr(*args, '=');
        size_t len = eq ? (size_t)(eq - *args) : strlen(*args);
        if (!valid_name(*args, len)) {
            fputs("export: invalid name\n", stderr);
            status = 1;
            continue;
        }
        if (eq) {
            *eq = '\0';
            if (setenv(*args, eq + 1, 1)) {
                perror("export");
                status = 1;
            }
            *eq = '=';
        }
    }
    return status;
}

static int current_dir(int print)
{
    size_t size = 128;
    char *dir = NULL;
    for (;;) {
        dir = resize(dir, size);
        if (getcwd(dir, size))
            break;
        if (errno != ERANGE) {
            perror("getcwd");
            free(dir);
            return 1;
        }
        size *= 2;
    }
    int result = print ? puts(dir) : setenv("PWD", dir, 1);
    free(dir);
    return result < 0;
}

int builtin(char **argv, Shell *sh)
{
    if (!strcmp(argv[0], "jobs") || !strcmp(argv[0], "fg") || !strcmp(argv[0], "bg"))
        return job_command(argv);
    if (!strcmp(argv[0], "export"))
        return export_vars(argv + 1);
    if (!strcmp(argv[0], "pwd"))
        return current_dir(1);
    if (!strcmp(argv[0], "cd")) {
        const char *path = argv[1] ? argv[1] : getenv("HOME");
        if (!path || (argv[1] && argv[2])) {
            fputs("cd: expected one path or HOME\n", stderr);
            return 1;
        }
        if (chdir(path)) {
            perror("cd");
            return 1;
        }
        return current_dir(0);
    }
    if (!strcmp(argv[0], "exit")) {
        if (argv[1] && argv[2]) {
            fputs("exit: too many arguments\n", stderr);
            return 1;
        }
        sh->exiting = 1;
        if (!argv[1])
            return sh->status;
        char *end;
        errno = 0;
        long code = strtol(argv[1], &end, 10);
        if (errno || end == argv[1] || *end) {
            fputs("exit: numeric argument required\n", stderr);
            return 2;
        }
        return (unsigned char)code;
    }
    return -1;
}
