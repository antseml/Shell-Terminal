#ifndef SHELL_H
#define SHELL_H

#include <stddef.h>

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
} Shell;

int execute(Node *n, Shell *sh);

int builtin(char **argv, Shell *sh);

#endif
