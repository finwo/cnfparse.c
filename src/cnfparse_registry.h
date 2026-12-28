#ifndef __FINWO_CNFPARSE_REGISTRY_H__
#define __FINWO_CNFPARSE_REGISTRY_H__

#include <stddef.h>
#include <stdio.h>

#include "cnfparse.h"

///
/// Registry API
/// ------------
///
/// A registry maps directive names to handlers and parses a file by
/// dispatching them through that table. Names are matched with `strcasecmp`.
/// Errors are reported through the process-global `cnf_errno` and
/// `cnf_errmsg` documented in `cnfparse.h`; there is no other hidden global
/// state, and that error state is not thread-safe. Allocation failures no
/// longer abort.
///

///
/// ### Types
///

/// <details>
///   <summary>cnf_directive_fn</summary>
///
///   Handler signature. `udata_reg` is the per-entry pointer from
///   cnf_registry_register, `udata_parse` the per-parse pointer from
///   cnf_registry_parse. The directive argument is owned by cnfparse; never
///   free it, copy what you keep. A return directive is always
///   re-dispatched, returning NULL lets the cnf_registry_parse loop read the
///   next directive from the stream. Returning a directive of your own name
///   loops forever, don't.
///
///   A handler signals failure by leaving `cnf_errno` set, typically from a
///   failed `cnf_directive_read`, paired with returning NULL; errors must be
///   paired with a NULL return. cnf_registry_parse then frees the directive
///   it passed in, stops the loop and returns NULL with the error preserved.
///<C
typedef struct cnf_directive *(*cnf_directive_fn)(FILE *fd,
    struct cnf_directive *directive, void *udata_reg, void *udata_parse);
///>
/// </details>

/// <details>
///   <summary>struct cnf_registry_entry</summary>
///
///   A registered name, handler and per-entry user data. Library-managed.
///<C
struct cnf_registry_entry {
  char             *name;
  cnf_directive_fn fn;
  void             *udata_reg;
};
///>
/// </details>

/// <details>
///   <summary>struct cnf_registry</summary>
///
///   The registry. Declare instances wherever you like; fields are
///   library-managed.
///<C
struct cnf_registry {
  struct cnf_registry_entry *entries;
  size_t                    count;
  size_t                    capacity;
};
///>
/// </details>

///
/// ### Methods
///

/// <details>
///   <summary>cnf_registry_init(reg)</summary>
///
///   Prepares a registry for use.
///<C
void cnf_registry_init(struct cnf_registry *reg);
///>
/// </details>

/// <details>
///   <summary>cnf_registry_free(reg)</summary>
///
///   Releases all memory the registry owns.
///<C
void cnf_registry_free(struct cnf_registry *reg);
///>
/// </details>

/// <details>
///   <summary>cnf_registry_register(reg, name, fn, udata_reg)</summary>
///
///   Maps a directive name to a handler; the name is copied. Names are
///   compared with `strcasecmp`, duplicates keep the first registration and
///   warn if logging is enabled. On allocation failure the registry is left
///   unchanged and `cnf_errno` is set (`ENOMEM`); a duplicate keeps the
///   first registration with `cnf_errno` 0.
///<C
void cnf_registry_register(struct cnf_registry *reg, const char *name,
    cnf_directive_fn fn, void *udata_reg);
///>
/// </details>

/// <details>
///   <summary>cnf_registry_parse(reg, fd, udata_parse)</summary>
///
///   Reads directives from fd and dispatches them until one is not supported,
///   which is returned to the caller. Dispatched directives are freed by the
///   loop, return directives are re-dispatched. udata_parse is passed
///   unchanged to every handler of this call.
///
///   A NULL return means EOF when `cnf_errno` is 0, or an error when it is
///   non-zero: the parse stopped, the directive handed to the failing
///   handler and any partial state have been freed. A handler error
///   (`cnf_errno` left set by the handler) ends the parse with that error
///   preserved. Budgets apply to each internal `cnf_directive_read`, so
///   `cnf_max_octets` bounds every single read, not the whole stream.
///<C
struct cnf_directive *cnf_registry_parse(struct cnf_registry *reg, FILE *fd,
    void *udata_parse);
///>
/// </details>

///
/// ### Sub-directive structure
///
/// Register a wrapper for an opener directive; the wrapper consumes the
/// opener directive itself, hands the stream to a sub-registry and
/// passthrough-returns the result, so the first directive the sub-registry
/// does not support is re-dispatched at the parent level. See
/// `examples/0010-registry.c`.

#endif // __FINWO_CNFPARSE_REGISTRY_H__
