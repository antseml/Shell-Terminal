#include "shell.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <errno.h>

static int run_line(char *line, Shell *sh)
{
    Token *tokens = lex(line);
    if (!tokens) {
        fputs("shell: unmatched quote or trailing escape\n", stderr);
        return 2;
    }
    if (tokens[0].kind == END) {
        free_tokens(tokens);
        return sh->status;
    }
    Node *root = parse(tokens);
    int status = 2;
    if (root)
        status = execute(root, sh);
    else
        fputs("shell: syntax error\n", stderr);
    free_tree(root);
    free_tokens(tokens);
    return status;
}

int main(void)
{
    Shell sh = {0};
    char *line = NULL;
    size_t size = 0;
    init_jobs();
    while (!sh.exiting) {
        if (prompt()) {
            sh.status = 130;
            continue;
        }
        errno = 0;
        if (getline(&line, &size, stdin) < 0) {
            if (errno == EINTR) {
                clearerr(stdin);
                continue;
            }
            break;
        }
        sh.status = run_line(line, &sh);
    }
    clear_jobs();
    free(line);
    return ferror(stdin) ? 1 : sh.status;
}
