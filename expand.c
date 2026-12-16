#include "shell.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int name_start(unsigned char c)
{
    return c == '_' || isalpha(c);
}

int valid_name(const char *s, size_t len)
{
    if (!len || !name_start(*s))
        return 0;
    for (size_t i = 1; i < len; ++i)
        if (!name_start(s[i]) && !isdigit((unsigned char)s[i]))
            return 0;
    return 1;
}

// A token can combine unquoted, single-quoted and double-quoted parts.
char *expand(const char *p, int status)
{
    char quote = 0;
    size_t used = 0, cap = strlen(p) + 1;
    char *result = resize(NULL, cap);
    while (*p) {
        char c = *p++;
        if (c == quote) {
            quote = 0;
        } else if (!quote && (c == '\'' || c == '"')) {
            quote = c;
        } else if (c == '\\' && quote != '\'' && *p &&
                   (!quote || strchr("\\\"$\x60", *p))) {
            result[used++] = *p++;
        } else if (c == '$' && quote != '\'' &&
                   (name_start(*p) || *p == '?' || *p == '{')) {
            char number[16];
            const char *value;
            if (*p == '?') {
                snprintf(number, sizeof number, "%d", status);
                value = number;
                ++p;
            } else {
                int braces = *p == '{';
                const char *start = p += braces;
                while (name_start(*p) || isdigit((unsigned char)*p))
                    ++p;
                size_t len = p - start;
                if (braces && (*p != '}' || !valid_name(start, len))) {
                    free(result);
                    return NULL;
                }
                p += braces;
                char *name = resize(NULL, len + 1);
                memcpy(name, start, len);
                name[len] = '\0';
                value = getenv(name);
                free(name);
                if (!value)
                    value = "";
            }
            size_t len = strlen(value);
            cap += len;
            result = resize(result, cap);
            memcpy(result + used, value, len);
            used += len;
        } else {
            result[used++] = c;
        }
    }
    result[used] = '\0';
    return result;
}
