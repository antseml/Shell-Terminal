#include "shell.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void *resize(void *ptr, size_t bytes)
{
    void *result = realloc(ptr, bytes);
    if (!result) {
        perror("realloc");
        exit(1);
    }
    return result;
}

void free_tokens(Token *tokens)
{
    for (size_t i = 0; tokens[i].kind != END; ++i)
        free(tokens[i].raw);
    free(tokens);
}

static Kind read_operator(const char **p)
{
    static const struct { const char *text; Kind kind; } ops[] = {
        {"&&", AND}, {"||", OR}, {">>", APPEND}, {"|", PIPE},
        {";", SEMI}, {"&", BACKGROUND}, {"<", INPUT}, {">", OUTPUT}
    };
    for (size_t i = 0; i < sizeof ops / sizeof ops[0]; ++i) {
        size_t len = strlen(ops[i].text);
        if (!strncmp(*p, ops[i].text, len)) {
            *p += len;
            return ops[i].kind;
        }
    }
    return WORD;
}

// Keep quoting intact until execution, when the environment is known.
static const char *word_end(const char *p)
{
    char quote = 0;
    while (*p) {
        if (!quote && (isspace((unsigned char)*p) || strchr("|;&<>", *p)))
            break;
        if (*p == '\\' && quote != '\'') {
            if (!p[1] || p[1] == '\n')
                return NULL;
            ++p;
        } else if (*p == quote) {
            quote = 0;
        } else if (!quote && (*p == '\'' || *p == '"')) {
            quote = *p;
        }
        ++p;
    }
    return quote ? NULL : p;
}

Token *lex(const char *p)
{
    Token *tokens = resize(NULL, (strlen(p) + 1) * sizeof *tokens);
    size_t n = 0;
    while (*p) {
        if (isspace((unsigned char)*p)) {
            ++p;
            continue;
        }
        const char *start = p;
        Kind kind = read_operator(&p);
        if (kind == WORD)
            p = word_end(p);
        if (!p) {
            tokens[n] = (Token){END, NULL};
            free_tokens(tokens);
            return NULL;
        }
        size_t len = p - start;
        char *raw = resize(NULL, len + 1);
        memcpy(raw, start, len);
        raw[len] = '\0';
        tokens[n++] = (Token){kind, raw};
    }
    tokens[n] = (Token){END, NULL};
    return tokens;
}
