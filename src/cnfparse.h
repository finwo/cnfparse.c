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
///   Returns a single directive (or NULL) from the file descriptor.
///
///   Arguments are separated by whitespace. Double-quoted strings may contain
///   spaces and support the escapes `\n`, `\t`, `\r`, `\\`, `\"` and `\'`;
///   unknown escapes keep the character verbatim, and `\0` becomes a literal
///   `0` (with a warning on stderr, unless logging is disabled).
///   Single-quoted strings are literal except for `\'`.
///<C
struct cnf_directive * cnf_directive_read(FILE *fd);
///>
/// </details>

#endif // __FINWO_CNFPARSE_H__
