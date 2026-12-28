#ifdef __cplusplus
extern "C" {
#endif

// includes/system {{{
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
// }}}
// includes/local {{{
#include "cnfparse_registry.h"
// }}}

// declarations/internal {{{
extern void cnf_ok(void);
extern void cnf_fail(int err, const char *msg);
extern void *cnf_hook_realloc(void *p, size_t s);
extern char *cnf_hook_strdup(const char *s);
extern void cnf_hook_free(void *p);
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
    cnf_hook_free(reg->entries[i].name);
  }
  cnf_hook_free(reg->entries);
  memset(reg, 0, sizeof(struct cnf_registry));
}
// }}}
// cnf_registry_register(reg,name,fn,udata_reg) {{{
void cnf_registry_register(struct cnf_registry *reg, const char *name,
    cnf_directive_fn fn, void *udata_reg) {
  cnf_ok();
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
    struct cnf_registry_entry *entries = cnf_hook_realloc(reg->entries,
        capacity * sizeof(struct cnf_registry_entry));
    if (!entries) { cnf_fail(ENOMEM, "out of memory"); return; }
    reg->entries  = entries;
    reg->capacity = capacity;
  }

  char *entry_name = cnf_hook_strdup(name);
  if (!entry_name) { cnf_fail(ENOMEM, "out of memory"); return; }
  reg->entries[reg->count].name      = entry_name;
  reg->entries[reg->count].fn        = fn;
  reg->entries[reg->count].udata_reg = udata_reg;
  reg->count++;
}
// }}}
// cnf_registry_parse(reg,fd,udata_parse) {{{
struct cnf_directive *cnf_registry_parse(struct cnf_registry *reg, FILE *fd,
    void *udata_parse) {
  struct cnf_directive *directive = NULL;

  cnf_ok();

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
    if (cnf_errno) { cnf_directive_free(directive); return NULL; }
    cnf_directive_free(directive);
    directive = return_directive;
  }
}
// }}}

#ifdef __cplusplus
} // extern "C"
#endif

// vim:fdm=marker:fdl=0
