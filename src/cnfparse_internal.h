#ifndef __FINWO_CNFPARSE_INTERNAL_H__
#define __FINWO_CNFPARSE_INTERNAL_H__

// Internal declarations shared between the cnfparse translation units. Not
// part of the public API and not exported; do not include from consumer code.

#include <stddef.h>

void cnf_ok(void);
void cnf_fail(int err, const char *msg);
void *cnf_hook_realloc(void *p, size_t s);
char *cnf_hook_strdup(const char *s);
void cnf_hook_free(void *p);

#endif // __FINWO_CNFPARSE_INTERNAL_H__
