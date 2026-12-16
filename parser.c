#include "shell.h"
#include <stdlib.h>

// Leaves borrow the original tokens. Operators own their subtrees.
static Node *node(Kind kind, Node *left, Node *right)
{
    Node *n = resize(NULL, sizeof *n);
    *n = (Node){.kind = kind, .left = left, .right = right};
    return n;
}

void free_tree(Node *n)
{
    if (!n)
        return;
    free_tree(n->left);
    free_tree(n->right);
    free(n);
}

static Node *command(Token **cursor)
{
    Token *start = *cursor;
    Token *t = start;
    while (t->kind == WORD || t->kind == INPUT ||
           t->kind == OUTPUT || t->kind == APPEND) {
        if (t->kind != WORD && (++t)->kind != WORD)
            return NULL;
        ++t;
    }
    if (t == start)
        return NULL;
    Node *n = node(WORD, NULL, NULL);
    n->first = start;
    n->count = t - start;
    *cursor = t;
    return n;
}

static Node *pipeline(Token **cursor)
{
    Node *left = command(cursor);
    while (left && (*cursor)->kind == PIPE) {
        ++*cursor;
        Node *right = command(cursor);
        if (!right) {
            free_tree(left);
            return NULL;
        }
        left = node(PIPE, left, right);
    }
    return left;
}

static Node *conditional(Token **cursor)
{
    Node *left = pipeline(cursor);
    while (left && ((*cursor)->kind == AND || (*cursor)->kind == OR)) {
        Kind op = (*cursor)++->kind;
        Node *right = pipeline(cursor);
        if (!right) {
            free_tree(left);
            return NULL;
        }
        left = node(op, left, right);
    }
    return left;
}

Node *parse(Token *t)
{
    Node *list = NULL;
    while (t->kind != END) {
        Node *group = conditional(&t);
        if (!group || (t->kind != END && t->kind != SEMI && t->kind != BACKGROUND)) {
            free_tree(group);
            free_tree(list);
            return NULL;
        }
        if (t->kind == BACKGROUND)
            group = node(BACKGROUND, group, NULL);
        list = list ? node(SEMI, list, group) : group;
        if (t->kind != END)
            ++t;
    }
    return list;
}
