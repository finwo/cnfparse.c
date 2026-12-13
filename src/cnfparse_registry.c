#ifdef __cplusplus
extern "C" {
#endif

// includes/system {{{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
// }}}
// includes/local {{{
#include "cnfparse_registry.h"
// }}}

#define CNF_REGISTRY_CAPACITY_INITIAL 8

// cnf_registry_init(reg) {{{
void cnf_registry_init(struct cnf_registry *reg) {
  reg->entries  = NULL;
  reg->count    = 0;
  reg->capacity = 0;
}
// }}}
// cnf_registry_free(reg) {{{
void cnf_registry_free(struct cnf_registry *reg) {
  for (size_t i = 0; i < reg->count; i++) {
    free(reg->entries[i].name);
  }
  free(reg->entries);
  memset(reg, 0, sizeof(struct cnf_registry));
}
// }}}
// cnf_registry_register(reg,name,fn,udata_reg) {{{
void cnf_registry_register(struct cnf_registry *reg, const char *name,
    cnf_directive_fn fn, void *udata_reg) {
  for (size_t i = 0; i < reg->count; i++) {
    if (strcasecmp(reg->entries[i].name, name) == 0) {
#ifdef CNFPARSE_LOG_ENABLED
      fprintf(stderr, "cnfparse: warning: duplicate directive '%s' ignored\n",
          name);
#endif
      return;
    }
  }

  if (reg->count == reg->capacity) {
    size_t capacity = reg->capacity ? reg->capacity * 2
                                    : CNF_REGISTRY_CAPACITY_INITIAL;
    struct cnf_registry_entry *entries =
      realloc(reg->entries, capacity * sizeof(struct cnf_registry_entry));
    if (!entries) abort();
    reg->entries  = entries;
    reg->capacity = capacity;
  }

  reg->entries[reg->count].name = strdup(name);
  if (!reg->entries[reg->count].name) abort();
  reg->entries[reg->count].fn        = fn;
  reg->entries[reg->count].udata_reg = udata_reg;
  reg->count++;
}
// }}}
// cnf_registry_parse(reg,fd,udata_parse) {{{
struct cnf_directive *cnf_registry_parse(struct cnf_registry *reg, FILE *fd,
    void *udata_parse) {
  struct cnf_directive *directive = NULL;

  for (;;) {
    if (!directive) {
      directive = cnf_directive_read(fd);
      if (!directive) return NULL;
    }

    cnf_directive_fn fn        = NULL;
    void            *udata_reg = NULL;
    for (size_t i = 0; i < reg->count; i++) {
      if (strcasecmp(reg->entries[i].name, directive->name) == 0) {
        fn        = reg->entries[i].fn;
        udata_reg = reg->entries[i].udata_reg;
        break;
      }
    }

    if (!fn) return directive;

    struct cnf_directive *return_directive = fn(fd, directive, udata_reg, udata_parse);
    cnf_directive_free(directive);
    directive = return_directive;
  }
}
// }}}

#ifdef __cplusplus
} // extern "C"
#endif

// vim:fdm=marker:fdl=0
