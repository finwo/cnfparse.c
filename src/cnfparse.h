#ifndef __FINWO_CNFPARSE_H__
#define __FINWO_CNFPARSE_H__

/// Logging
/// -------
///
/// Warnings are written to stderr unless logging is disabled at compile time
/// by defining `CNFPARSE_NO_LOG`, or `CNFPARSE_LOG` as `0`.
///
#if !defined(CNFPARSE_NO_LOG) && (!defined(CNFPARSE_LOG) || CNFPARSE_LOG != 0)
#define CNFPARSE_LOG_ENABLED
#endif

#include <errno.h>
#include <stddef.h>
#include <stdio.h>

///
/// Tokenizer API
/// -------------

///
/// ### Structures
///

/// <details>
///   <summary>struct cnf_directive</summary>
///
///   The main handle of the cnfparse library
///<C
struct cnf_directive {
  char   *name;
  size_t argc;
  char   **argv;
};
///>
/// </details>

///
/// ### Errors
///

/// <details>
///   <summary>cnf_errno</summary>
///
///   Process-global error number, set by the public entry points
///   (`cnf_directive_read`, `cnf_registry_register`, `cnf_registry_parse`)
///   and cleared on entry to each of them. Handlers signal failure by
///   leaving it set, typically from their own failed `cnf_directive_read`;
///   `cnf_registry_parse` checks it after every handler call and never
///   clears it between loop iterations.
///
///   A `NULL` return from a pointer-returning function means EOF when
///   `cnf_errno` is 0, and an error when it is non-zero:
///
///   - `ENOMEM`: an allocation failed
///   - `E2BIG`: a budget was exceeded (see Budgets)
///   - `EINVAL`: an unexpected buffer error
///   - `EPROTO`: the tokenizer state machine reached an impossible state; an
///     internal invariant violation, unreachable via input under the current
///     machine
///
///   On error any partial state has already been freed by the library. Not
///   thread-safe.
///<C
extern int cnf_errno;
///>
/// </details>

/// <details>
///   <summary>cnf_errmsg</summary>
///
///   Process-global static error description paired with `cnf_errno`, or
///   `NULL` when there is no error. Owned by the library; do not free. Not
///   thread-safe.
///<C
extern const char *cnf_errmsg;
///>
/// </details>

///
/// ### Budgets
///

/// <details>
///   <summary>cnf_max_arg_len</summary>
///
///   Process-global cap on the accumulated bytes of a single directive
///   element, name or argument, counted after unescaping; `0` means
///   unlimited. Breaching the cap fails the call with `E2BIG`. Not
///   thread-safe.
///<C
extern size_t cnf_max_arg_len;
///>
/// </details>

/// <details>
///   <summary>cnf_max_argc</summary>
///
///   Process-global cap on the number of argv entries per directive; the
///   name is not an argv entry and is not counted; `0` means unlimited.
///   Breaching the cap fails the call with `E2BIG`. Not thread-safe.
///<C
extern size_t cnf_max_argc;
///>
/// </details>

/// <details>
///   <summary>cnf_max_octets</summary>
///
///   Process-global cap on the input bytes consumed per public call; `0`
///   means unlimited. Inside `cnf_registry_parse` it bounds each internal
///   `cnf_directive_read`, not the whole stream; stream-wide caps remain
///   the consumer's job. Breaching the cap fails the call with `E2BIG`. Not
///   thread-safe.
///<C
extern size_t cnf_max_octets;
///>
/// </details>

///
/// ### Allocator
///

/// <details>
///   <summary>cnf_set_allocator(calloc, realloc, strdup, free)</summary>
///
///   Installs allocator hooks governing every allocation and free cnfparse
///   performs, including `cnf_directive_free` and `cnf_registry_free`. Each
///   slot is independent: a `NULL` slot selects the libc default, and
///   passing all `NULL` restores fully default behavior.
///
///   Process-global, not thread-safe. Do not swap allocators while
///   directives parsed under a different allocator are still retained.
///
///   When a custom `realloc` or `free` hook is installed, each
///   `cnf_directive_read` call saves buf's current allocator with
///   `buf_get_allocator`, temporarily installs cnfparse's pair with
///   `buf_set_allocator` for the duration of the call, and restores the
///   saved pair on every exit path. When no custom `realloc` or `free` hook
///   is installed, cnfparse never touches buf's allocator, so an
///   application's own `buf_set_allocator` settings are never overridden by
///   merely using cnfparse.
///<C
void cnf_set_allocator(void *(*calloc)(size_t, size_t),
    void *(*realloc)(void*, size_t), char *(*strdup)(const char*),
    void (*free)(void*));
///>
/// </details>

///
/// ### Methods
///

/// <details>
///   <summary>cnf_directive_free(subject)</summary>
///
///   Frees the memory used by a directive
///<C
void cnf_directive_free(struct cnf_directive *subject);
///>
/// </details>

/// <details>
///   <summary>cnf_directive_read(fd)</summary>
///
///   Returns a single directive from the file descriptor. `NULL` means EOF
///   when `cnf_errno` is 0, or an error when it is non-zero: `ENOMEM` when
///   an allocation failed, `E2BIG` when a budget was exceeded. On error any
///   partial directive has already been freed.
///
///   Arguments are separated by whitespace. A backslash directly before a
///   newline continues the line (interfaces(5) line continuation), in any
///   context including quoted strings and comments. Double-quoted strings may
///   contain spaces and support the escapes `\n`, `\t`, `\r`, `\\`, `\"` and
///   `\'`; unknown escapes keep the character verbatim, and `\0` becomes a
///   literal `0` (with a warning on stderr, unless logging is disabled).
///   Single-quoted strings are literal except for `\'`.
///<C
struct cnf_directive * cnf_directive_read(FILE *fd);
///>
/// </details>

#endif // __FINWO_CNFPARSE_H__
