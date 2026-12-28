finwo/cnfparse
==============

> Small library to make config parsing easier

This library makes use of [dep](https://github.com/finwo/dep) to manage its
dependencies and exports.

Installation
------------

```sh
dep add finwo/cnfparse
dep install
```

After that, simply add `include lib/.dep/config.mk` in your makefile and include
the header file by adding `#include "finwo/cnfparse.h`.

Logging
-------

Warnings are written to stderr unless logging is disabled at compile time
by defining `CNFPARSE_NO_LOG`, or `CNFPARSE_LOG` as `0`.


Tokenizer API
-------------

### Structures

<details>
  <summary>struct cnf_directive</summary>

  The main handle of the cnfparse library

```C
struct cnf_directive {
 char   *name;
 size_t argc;
 char   **argv;
};
```

</details>

### Errors

<details>
  <summary>cnf_errno</summary>

  Process-global error number, set by the public entry points
  (`cnf_directive_read`, `cnf_registry_register`, `cnf_registry_parse`)
  and cleared on entry to each of them. Handlers signal failure by
  leaving it set, typically from their own failed `cnf_directive_read`;
  `cnf_registry_parse` checks it after every handler call and never
  clears it between loop iterations.

  A `NULL` return from a pointer-returning function means EOF when
  `cnf_errno` is 0, and an error when it is non-zero:

  - `ENOMEM`: an allocation failed
  - `E2BIG`: a budget was exceeded (see Budgets)
  - `EINVAL`: an unexpected buffer error
  - `EPROTO`: the tokenizer state machine reached an impossible state; an
    internal invariant violation, unreachable via input under the current
    machine

  On error any partial state has already been freed by the library. Not
  thread-safe.

```C
extern int cnf_errno;
```

</details>
<details>
  <summary>cnf_errmsg</summary>

  Process-global static error description paired with `cnf_errno`, or
  `NULL` when there is no error. Owned by the library; do not free. Not
  thread-safe.

```C
extern const char *cnf_errmsg;
```

</details>

### Budgets

<details>
  <summary>cnf_max_arg_len</summary>

  Process-global cap on the accumulated bytes of a single directive
  element, name or argument, counted after unescaping; `0` means
  unlimited. Breaching the cap fails the call with `E2BIG`. Not
  thread-safe.

```C
extern size_t cnf_max_arg_len;
```

</details>
<details>
  <summary>cnf_max_argc</summary>

  Process-global cap on the number of argv entries per directive; the
  name is not an argv entry and is not counted; `0` means unlimited.
  Breaching the cap fails the call with `E2BIG`. Not thread-safe.

```C
extern size_t cnf_max_argc;
```

</details>
<details>
  <summary>cnf_max_octets</summary>

  Process-global cap on the input bytes consumed per public call; `0`
  means unlimited. Inside `cnf_registry_parse` it bounds each internal
  `cnf_directive_read`, not the whole stream; stream-wide caps remain
  the consumer's job. Breaching the cap fails the call with `E2BIG`. Not
  thread-safe.

```C
extern size_t cnf_max_octets;
```

</details>

### Allocator

<details>
  <summary>cnf_set_allocator(calloc, realloc, strdup, free)</summary>

  Installs allocator hooks governing every allocation and free cnfparse
  performs, including `cnf_directive_free` and `cnf_registry_free`. Each
  slot is independent: a `NULL` slot selects the libc default, and
  passing all `NULL` restores fully default behavior.

  Process-global, not thread-safe. Do not swap allocators while
  directives parsed under a different allocator are still retained.

  When a custom `realloc` or `free` hook is installed, each
  `cnf_directive_read` call saves buf's current allocator with
  `buf_get_allocator`, temporarily installs cnfparse's pair with
  `buf_set_allocator` for the duration of the call, and restores the
  saved pair on every exit path. When no custom `realloc` or `free` hook
  is installed, cnfparse never touches buf's allocator, so an
  application's own `buf_set_allocator` settings are never overridden by
  merely using cnfparse.

```C
void cnf_set_allocator(void *(*calloc)(size_t, size_t),
   void *(*realloc)(void*, size_t), char *(*strdup)(const char*),
   void (*free)(void*));
```

</details>

### Methods

<details>
  <summary>cnf_directive_free(subject)</summary>

  Frees the memory used by a directive

```C
void cnf_directive_free(struct cnf_directive *subject);
```

</details>
<details>
  <summary>cnf_directive_read(fd)</summary>

  Returns a single directive from the file descriptor. `NULL` means EOF
  when `cnf_errno` is 0, or an error when it is non-zero: `ENOMEM` when
  an allocation failed, `E2BIG` when a budget was exceeded. On error any
  partial directive has already been freed.

  Arguments are separated by whitespace. Double-quoted strings may contain
  spaces and support the escapes `\n`, `\t`, `\r`, `\\`, `\"` and `\'`;
  unknown escapes keep the character verbatim, and `\0` becomes a literal
  `0` (with a warning on stderr, unless logging is disabled).
  Single-quoted strings are literal except for `\'`.

```C
struct cnf_directive * cnf_directive_read(FILE *fd);
```

</details>

Registry API
------------

A registry maps directive names to handlers and parses a file by
dispatching them through that table. Names are matched with `strcasecmp`.
Errors are reported through the process-global `cnf_errno` and
`cnf_errmsg` documented in `cnfparse.h`; there is no other hidden global
state, and that error state is not thread-safe. Allocation failures no
longer abort.


### Types

<details>
  <summary>cnf_directive_fn</summary>

  Handler signature. `udata_reg` is the per-entry pointer from
  cnf_registry_register, `udata_parse` the per-parse pointer from
  cnf_registry_parse. The directive argument is owned by cnfparse; never
  free it, copy what you keep. A return directive is always
  re-dispatched, returning NULL lets the cnf_registry_parse loop read the
  next directive from the stream. Returning a directive of your own name
  loops forever, don't.

  A handler signals failure by leaving `cnf_errno` set, typically from a
  failed `cnf_directive_read`, paired with returning NULL; errors must be
  paired with a NULL return. cnf_registry_parse then frees the directive
  it passed in, stops the loop and returns NULL with the error preserved.

```C
typedef struct cnf_directive *(*cnf_directive_fn)(FILE *fd,
   struct cnf_directive *directive, void *udata_reg, void *udata_parse);
```

</details>
<details>
  <summary>struct cnf_registry_entry</summary>

  A registered name, handler and per-entry user data. Library-managed.

```C
struct cnf_registry_entry {
 char             *name;
 cnf_directive_fn fn;
 void             *udata_reg;
};
```

</details>
<details>
  <summary>struct cnf_registry</summary>

  The registry. Declare instances wherever you like; fields are
  library-managed.

```C
struct cnf_registry {
 struct cnf_registry_entry *entries;
 size_t                    count;
 size_t                    capacity;
};
```

</details>

### Methods

<details>
  <summary>cnf_registry_init(reg)</summary>

  Prepares a registry for use.

```C
void cnf_registry_init(struct cnf_registry *reg);
```

</details>
<details>
  <summary>cnf_registry_free(reg)</summary>

  Releases all memory the registry owns.

```C
void cnf_registry_free(struct cnf_registry *reg);
```

</details>
<details>
  <summary>cnf_registry_register(reg, name, fn, udata_reg)</summary>

  Maps a directive name to a handler; the name is copied. Names are
  compared with `strcasecmp`, duplicates keep the first registration and
  warn if logging is enabled. On allocation failure the registry is left
  unchanged and `cnf_errno` is set (`ENOMEM`); a duplicate keeps the
  first registration with `cnf_errno` 0.

```C
void cnf_registry_register(struct cnf_registry *reg, const char *name,
   cnf_directive_fn fn, void *udata_reg);
```

</details>
<details>
  <summary>cnf_registry_parse(reg, fd, udata_parse)</summary>

  Reads directives from fd and dispatches them until one is not supported,
  which is returned to the caller. Dispatched directives are freed by the
  loop, return directives are re-dispatched. udata_parse is passed
  unchanged to every handler of this call.

  A NULL return means EOF when `cnf_errno` is 0, or an error when it is
  non-zero: the parse stopped, the directive handed to the failing
  handler and any partial state have been freed. A handler error
  (`cnf_errno` left set by the handler) ends the parse with that error
  preserved. Budgets apply to each internal `cnf_directive_read`, so
  `cnf_max_octets` bounds every single read, not the whole stream.

```C
struct cnf_directive *cnf_registry_parse(struct cnf_registry *reg, FILE *fd,
   void *udata_parse);
```

</details>

### Sub-directive structure

Register a wrapper for an opener directive; the wrapper consumes the
opener directive itself, hands the stream to a sub-registry and
passthrough-returns the result, so the first directive the sub-registry
does not support is re-dispatched at the parent level. See
`examples/0010-registry.c`.

License
-------

cnfparse.c source code is available under the [FGPL License](LICENSE.md)
