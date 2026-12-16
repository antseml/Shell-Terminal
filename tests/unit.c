#include "../shell.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void check_word(const char *raw, const char *expected)
{
    char *result = expand(raw, 17);
    assert(result && !strcmp(result, expected));
    free(result);
}

int main(void)
{
    assert(!lex("echo 'unfinished"));
    assert(!lex("echo \\"));
    Token *t = lex("a 'x|y' b\\ c|d>>out&&e||f&g;");
    assert(t && t[3].kind == PIPE && t[5].kind == APPEND);
    Node *n = parse(t);
    assert(n && n->kind == SEMI && n->left->kind == BACKGROUND);
    Node *group = n->left->left;
    assert(group->kind == OR && group->left->kind == AND);
    assert(group->left->left->kind == PIPE);
    assert(group->left->left->left->count == 3);
    free_tree(n);
    free_tokens(t);

    const char *bad[] = {"| a", "a &&", "b >", "c ; ; d", "d | | e", NULL};
    for (int i = 0; bad[i]; ++i) {
        t = lex(bad[i]);
        assert(t && !parse(t));
        free_tokens(t);
    }

    setenv("TEST_VAR", "a b", 1);
    check_word("x'$TEST_VAR'\"$TEST_VAR\"", "x$TEST_VARa b");
    check_word("\\$TEST_VAR", "$TEST_VAR");
    check_word("''", "");
    check_word("$?", "17");
    check_word("${TEST_VAR}z", "a bz");
    assert(!expand("${bad", 0));
    puts("unit: OK");
    return 0;
}
