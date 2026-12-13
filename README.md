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

  Returns a single directive (or NULL) from the file descriptor.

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
There is no global state and no error concept: failures are the consumer's
data, and OOM aborts.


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
  warn if logging is enabled.

```C
void cnf_registry_register(struct cnf_registry *reg, const char *name,
   cnf_directive_fn fn, void *udata_reg);
```

</details>
<details>
  <summary>cnf_registry_parse(reg, fd, udata_parse)</summary>

  Reads directives from fd and dispatches them until one is not supported,
  which is returned to the caller; NULL at EOF. Dispatched directives are
  freed by the loop, return directives are re-dispatched. udata_parse is
  passed unchanged to every handler of this call.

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
