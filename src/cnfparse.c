#ifdef __cplusplus
extern "C" {
#endif

// includes/system {{{
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
// }}}
// includes/deps {{{
#include "finwo/buf.h"
// }}}
// includes/local {{{
#include "cnfparse.h"
// }}}

#define STATE_BLANK   0
#define STATE_COMMENT 1
#define STATE_DQUOTE  2
#define STATE_SQUOTE  3
#define STATE_WORD    4

// cnf_unescape(c) {{{
// Unknown escapes keep the character verbatim
static int cnf_unescape(char c) {
  switch (c) {
    case 'n':  return '\n';
    case 't':  return '\t';
    case 'r':  return '\r';
    case '\\': return '\\';
    case '"':  return '"';
    case '\'': return '\'';
    case '0':
#ifdef CNFPARSE_LOG_ENABLED
      fprintf(stderr, "cnfparse: warning: \\0 becomes '0', not a null byte\n");
#endif
      return '0';
    default:   return c;
  }
}
// }}}

// cnf_directive_append(subject,value,len) {{{
// caller frees
void cnf_directive_append(struct cnf_directive *subject, char *value, size_t len) {
  if (!value) value = ""; // len is leading, not value
  char *val = calloc(1, len+1);
  if (!val) abort();
  memcpy(val, value, len);
  if (!subject->name) {
    subject->name = val;
    return;
  }
  char **argv = realloc(subject->argv, (subject->argc + 1) * sizeof(char*));
  if (!argv) abort();
  subject->argv = argv;
  subject->argv[subject->argc++] = val;
}
// }}}
// cnf_directive_free(subject) {{{
void cnf_directive_free(struct cnf_directive *subject) {
  if (!subject) return;
  if (subject->name) {
    free(subject->name);
  }
  for(size_t i = 0 ; i < subject->argc ; i++) {
    free(subject->argv[i]);
  }
  if (subject->argv) {
    free(subject->argv);
  }
  free(subject);
}
// }}}
// cnf_directive_read(fd) {{{
struct cnf_directive * cnf_directive_read(FILE *fd) {
  if (feof(fd)) return NULL;

  struct buf *acc = calloc(1, sizeof(struct buf));
  if (!acc) abort();
  struct cnf_directive *output = calloc(1, sizeof(struct cnf_directive));
  if (!output) abort();

  int state = STATE_BLANK;
  char c;
  bool escape;

  while(!feof(fd)) {
    if (!fread(&c, sizeof(char), 1, fd)) break;

    switch(state) {
      case STATE_BLANK:
        switch(c) {
          case ' ':
          case '\t':
          case '\r':
            // Skip leading whitespace
            // Consume without further action
            continue;
          case '\n':
            // Output directive if we have something
            if (output->name) goto cnf_directive_read_finalize;
            continue;
          case '#':
            state = STATE_COMMENT;
            continue;
          case '"':
            state = STATE_DQUOTE;
            escape = false;
            continue;
          case '\'':
            state = STATE_SQUOTE;
            escape = false;
            continue;
          default:
            if (buf_append_byte(acc, c) != 0) abort();
            state = STATE_WORD;
            continue;
        }
        break;
      case STATE_COMMENT:
        switch(c) {
          case '\n': // newline breaks comment
            if (output->name) goto cnf_directive_read_finalize; // Operator = directive complete
            state = STATE_BLANK;                                // No operator = read one more line
            // acc->len = 0;
            continue;
          default:
            // Consume without further action
            continue;
        }
        break;
      case STATE_DQUOTE:
        if (escape) {
          if (buf_append_byte(acc, (char)cnf_unescape(c)) != 0) abort();
          escape = false;
          continue;
        }
        if (c == '\\') {
          escape = true;
          continue;
        }
        if (c == '"') {
          cnf_directive_append(output, acc->dat, acc->len);
          state = STATE_BLANK;
          memset(acc->dat, 0, acc->cap);
          acc->len = 0;
          continue;
        }
        if (buf_append_byte(acc, c) != 0) abort();
        continue;
      case STATE_SQUOTE:
        if (escape) {
          // only \' is an escape inside single quotes; any other backslash stays literal
          if (c == '\'') {
            if (buf_append_byte(acc, '\'') != 0) abort();
          } else {
            if (buf_append_byte(acc, '\\') != 0) abort();
            if (buf_append_byte(acc, c) != 0) abort();
          }
          escape = false;
          continue;
        }
        if (c == '\\') {
          escape = true;
          continue;
        }
        if (c == '\'') {
          cnf_directive_append(output, acc->dat, acc->len);
          state = STATE_BLANK;
          memset(acc->dat, 0, acc->cap);
          acc->len = 0;
          continue;
        }
        if (buf_append_byte(acc, c) != 0) abort();
        continue;
      case STATE_WORD:
        switch(c) {
          case ' ':
          case '\t':
          case '\r':
          case '\n':
            // whitespace breaks word
            cnf_directive_append(output, acc->dat, acc->len);
            state = STATE_BLANK;
            memset(acc->dat, 0, acc->cap);
            acc->len = 0;
            if ('\n' == c) {
              goto cnf_directive_read_finalize;
            }
            continue;
          default:
            // append char to word
            if (buf_append_byte(acc, c) != 0) abort();
            continue;
        }
        break;
      default:
        fprintf(stderr, "Invalid state: %d\n", state);
        exit(1);
    }

  }

cnf_directive_read_finalize:
  if (acc->len) {
    cnf_directive_append(output, acc->dat, acc->len);
  }
  if (buf_clear(acc) != 0) abort();
  free(acc);
  if (!output->name) {
    free(output);
    return NULL;
  }
  return output;
}
// }}}

#ifdef __cplusplus
} // extern "C"
#endif

// vim:fdm=marker:fdl=0
