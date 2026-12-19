#ifndef SHELL_H
#define SHELL_H

#include <stddef.h>
#include <sys/types.h>

typedef enum {
    END, WORD, PIPE, AND, OR, SEMI, BACKGROUND, INPUT, OUTPUT, APPEND
} Kind;

typedef struct {
    Kind kind;
    char *raw;
} Token;

void *resize(void *ptr, size_t bytes);
Token *lex(const char *line);
void free_tokens(Token *tokens);

typedef struct Node {
    Kind kind;
    struct Node *left, *right;
    Token *first;
    size_t count;
} Node;

Node *parse(Token *tokens);
void free_tree(Node *tree);

int valid_name(const char *s, size_t len);
char *expand(const char *raw, int status);

typedef struct {
    int status;
    int exiting;
    int worker;
} Shell;

int execute(Node *n, Shell *sh);

int builtin(char **argv, Shell *sh);

void init_jobs(void);
void child_setup(pid_t group);
void clear_jobs(void);
int prompt(void);
int job_command(char **argv);
int track(pid_t *pids, size_t count, const char *name, int background, int gate);

#endif
