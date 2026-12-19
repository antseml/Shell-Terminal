#include "shell.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/wait.h>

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
    while (!sh.exiting) {
        while (waitpid(-1, NULL, WNOHANG) > 0) {
            // Collect completed background commands between prompts.
        }
        if (isatty(STDIN_FILENO)) {
            fputs("shell$ ", stderr);
            fflush(stderr);
        }
        if (getline(&line, &size, stdin) < 0)
            break;
        sh.status = run_line(line, &sh);
    }
    free(line);
    return ferror(stdin) ? 1 : sh.status;
}
