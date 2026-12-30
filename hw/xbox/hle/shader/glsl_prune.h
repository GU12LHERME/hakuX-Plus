/*
 * hakuX Plus HLE GPU: the helper functions a generated shader doesn't call,
 * taken out of its text. The parse of the text is most of a new shader's
 * way to SPIR-V, and most of the text was helpers.
 */
#ifndef HLE_GLSL_PRUNE_H
#define HLE_GLSL_PRUNE_H

#include <ctype.h>
#include <stdbool.h>
#include <string.h>

/* name's definition in src: it starts a line, "<type> <name>(", and ends
 * with a line that is "}", or with its own line when that ends in "}" */
static inline char *hle_glsl_func(char *src, const char *name, char **end)
{
    const size_t n = strlen(name);
    for (char *p = src; (p = strstr(p, name)) != NULL; p += n) {
        if (p[n] != '(' || p == src || p[-1] != ' ') {
            continue;
        }
        char *line = p - 1;
        while (line > src && line[-1] != '\n' && (isalnum((unsigned char)line[-1]) || line[-1] == '_')) {
            line--;
        }
        if (line > src && line[-1] != '\n') {
            continue;                   /* a call, or a type of two words */
        }
        char *eol = strchr(p, '\n');
        if (!eol) {
            return NULL;
        }
        if (eol[-1] == '}') {
            *end = eol + 1;
            return line;
        }
        char *e = strstr(eol, "\n}\n");
        *end = e ? e + 3 : NULL;
        return e ? line : NULL;
    }
    return NULL;
}

static inline bool hle_glsl_called(const char *p, const char *end, const char *name)
{
    const size_t n = strlen(name);
    for (; (p = strstr(p, name)) != NULL && (!end || p < end); p += n) {
        if (p[n] == '(' && !isalnum((unsigned char)p[-1]) && p[-1] != '_') {
            return true;
        }
    }
    return false;
}

/* Takes the functions of names (NULL ends it) nothing calls out of src (len
 * characters), a helper's own helpers too; the new length. */
static inline size_t hle_glsl_prune(char *src, size_t len, const char *const *names)
{
    for (bool again = true; again;) {
        again = false;
        for (const char *const *n = names; *n; n++) {
            char *end, *f = hle_glsl_func(src, *n, &end);
            if (!f || hle_glsl_called(end, NULL, *n)) {     /* (GLSL: defined before it is called) */
                continue;
            }
            memmove(f, end, len - (size_t)(end - src) + 1);
            len -= (size_t)(end - f);
            again = true;
        }
    }
    return len;
}

#endif
