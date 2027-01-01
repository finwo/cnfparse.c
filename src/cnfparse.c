// strdup is POSIX; declare the requirement for strict C99 TUs
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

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
#include "cnfparse_internal.h"
// }}}

#define STATE_BLANK   0
#define STATE_COMMENT 1
#define STATE_DQUOTE  2
#define STATE_SQUOTE  3
#define STATE_WORD    4

// globals {{{
int cnf_errno = 0;
const char *cnf_errmsg = NULL;
size_t cnf_max_arg_len = 0;
size_t cnf_max_argc = 0;
size_t cnf_max_octets = 0;
int cnf_test_state = 0;
// }}}
// allocator statics {{{
static void *(*_cnf_calloc)(size_t,size_t) = calloc;
static void *(*_cnf_realloc)(void*,size_t) = realloc;
static char *(*_cnf_strdup)(const char*) = strdup;
static void (*_cnf_free)(void*) = free;
static int _cnf_allocator_custom = 0;
// }}}

// cnf_set_allocator(calloc,realloc,strdup,free) {{{
void cnf_set_allocator(void *(*calloc_fn)(size_t, size_t),
    void *(*realloc_fn)(void*, size_t), char *(*strdup_fn)(const char*),
    void (*free_fn)(void*)) {
  _cnf_calloc  = calloc_fn  ? calloc_fn  : calloc;
  _cnf_realloc = realloc_fn ? realloc_fn : realloc;
  _cnf_strdup  = strdup_fn  ? strdup_fn  : strdup;
  _cnf_free    = free_fn    ? free_fn    : free;
  _cnf_allocator_custom = (_cnf_realloc != realloc || _cnf_free != free);
}
// }}}
// cnf_ok() {{{
void cnf_ok(void) {
  cnf_errno = 0;
  cnf_errmsg = NULL;
}
// }}}
// cnf_fail(err,msg) {{{
void cnf_fail(int err, const char *msg) {
  cnf_errno = err;
  cnf_errmsg = msg;
#ifdef CNFPARSE_LOG_ENABLED
  fprintf(stderr, "cnfparse: error: %s\n", msg);
#endif
}
// }}}
// cnf_hook_calloc(n,s) {{{
static void *cnf_hook_calloc(size_t n, size_t s) {
  return _cnf_calloc(n, s);
}
// }}}
// cnf_hook_realloc(p,s) {{{
void *cnf_hook_realloc(void *p, size_t s) {
  return _cnf_realloc(p, s);
}
// }}}
// cnf_hook_strdup(s) {{{
char *cnf_hook_strdup(const char *s) {
  return _cnf_strdup(s);
}
// }}}
// cnf_hook_free(p) {{{
void cnf_hook_free(void *p) {
  _cnf_free(p);
}
// }}}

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
static void cnf_directive_append(struct cnf_directive *subject, const char *value, size_t len) {
  if (!value) value = ""; // len is leading, not value
  if (!subject->name) {
    char *val = cnf_hook_calloc(1, len+1);
    if (!val) { cnf_fail(ENOMEM, "out of memory"); return; }
    memcpy(val, value, len);
    subject->name = val;
    return;
  }
  if (cnf_max_argc && subject->argc + 1 > cnf_max_argc) {
    cnf_fail(E2BIG, "argument count budget exceeded");
    return;
  }
  char *val = cnf_hook_calloc(1, len+1);
  if (!val) { cnf_fail(ENOMEM, "out of memory"); return; }
  memcpy(val, value, len);
  char **argv = cnf_hook_realloc(subject->argv, (subject->argc + 1) * sizeof(char*));
  if (!argv) {
    cnf_hook_free(val);
    cnf_fail(ENOMEM, "out of memory");
    return;
  }
  subject->argv = argv;
  subject->argv[subject->argc++] = val;
}
// }}}
// cnf_directive_free(subject) {{{
void cnf_directive_free(struct cnf_directive *subject) {
  if (!subject) return;
  if (subject->name) {
    cnf_hook_free(subject->name);
  }
  for(size_t i = 0 ; i < subject->argc ; i++) {
    cnf_hook_free(subject->argv[i]);
  }
  if (subject->argv) {
    cnf_hook_free(subject->argv);
  }
  cnf_hook_free(subject);
}
// }}}
// cnf_acc_byte(acc,c) {{{
static void cnf_acc_byte(struct buf *acc, char c) {
  if (cnf_max_arg_len && acc->len + 1 > cnf_max_arg_len) {
    cnf_fail(E2BIG, "argument length budget exceeded");
    return;
  }
  int rc = buf_append_byte(acc, c);
  if (rc == BUF_ERRNO_OOM) cnf_fail(ENOMEM, "out of memory");
  else if (rc != 0) cnf_fail(EINVAL, "buffer error");
}
// }}}
// cnf_join_continued(fd) {{{
// interfaces(5): strip backslash-newline at buffer level (config.c read_line)
static bool cnf_join_continued(FILE *fd) {
  int next = fgetc(fd);
  if (next == '\n') return true;
  if (next != EOF) ungetc(next, fd);
  return false;
}
// }}}
// cnf_directive_read(fd) {{{
struct cnf_directive * cnf_directive_read(FILE *fd) {
  cnf_ok();
  if (feof(fd)) return NULL;

  void *(*_buf_realloc)(void*,size_t) = NULL;
  void (*_buf_free)(void*) = NULL;
  int buf_window = _cnf_allocator_custom;
  if (buf_window) {
    buf_get_allocator(&_buf_realloc, &_buf_free);
    buf_set_allocator(_cnf_realloc, _cnf_free);
  }

  struct buf *acc = NULL;
  struct cnf_directive *output = NULL;
  acc = cnf_hook_calloc(1, sizeof(struct buf));
  if (!acc) { cnf_fail(ENOMEM, "out of memory"); goto cnf_directive_read_error; }
  output = cnf_hook_calloc(1, sizeof(struct cnf_directive));
  if (!output) { cnf_fail(ENOMEM, "out of memory"); goto cnf_directive_read_error; }

  size_t octets = 0;
  int state = STATE_BLANK;
  char c;
  bool escape = false;

  while(!feof(fd)) {
    if (!fread(&c, sizeof(char), 1, fd)) break;
    octets++;
    if (cnf_max_octets && octets > cnf_max_octets) {
      cnf_fail(E2BIG, "octet budget exceeded");
      goto cnf_directive_read_error;
    }
    if (cnf_test_state) state = cnf_test_state;

    if (c == '\\' && cnf_join_continued(fd)) {
      octets++;
      escape = false;
      continue;
    }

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
            cnf_acc_byte(acc, c);
            if (cnf_errno) goto cnf_directive_read_error;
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
          cnf_acc_byte(acc, (char)cnf_unescape(c));
          if (cnf_errno) goto cnf_directive_read_error;
          escape = false;
          continue;
        }
        if (c == '\\') {
          escape = true;
          continue;
        }
        if (c == '"') {
          cnf_directive_append(output, acc->dat, acc->len);
          if (cnf_errno) goto cnf_directive_read_error;
          state = STATE_BLANK;
          memset(acc->dat, 0, acc->cap);
          acc->len = 0;
          continue;
        }
        cnf_acc_byte(acc, c);
        if (cnf_errno) goto cnf_directive_read_error;
        continue;
      case STATE_SQUOTE:
        if (escape) {
          // only \' is an escape inside single quotes; any other backslash stays literal
          if (c == '\'') {
            cnf_acc_byte(acc, '\'');
            if (cnf_errno) goto cnf_directive_read_error;
          } else {
            cnf_acc_byte(acc, '\\');
            if (cnf_errno) goto cnf_directive_read_error;
            cnf_acc_byte(acc, c);
            if (cnf_errno) goto cnf_directive_read_error;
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
          if (cnf_errno) goto cnf_directive_read_error;
          state = STATE_BLANK;
          memset(acc->dat, 0, acc->cap);
          acc->len = 0;
          continue;
        }
        cnf_acc_byte(acc, c);
        if (cnf_errno) goto cnf_directive_read_error;
        continue;
      case STATE_WORD:
        switch(c) {
          case ' ':
          case '\t':
          case '\r':
          case '\n':
            // whitespace breaks word
            cnf_directive_append(output, acc->dat, acc->len);
            if (cnf_errno) goto cnf_directive_read_error;
            state = STATE_BLANK;
            memset(acc->dat, 0, acc->cap);
            acc->len = 0;
            if ('\n' == c) {
              goto cnf_directive_read_finalize;
            }
            continue;
          default:
            cnf_acc_byte(acc, c);
            if (cnf_errno) goto cnf_directive_read_error;
            continue;
        }
        break;
      default:
        cnf_fail(EPROTO, "internal state error");
        goto cnf_directive_read_error;
    }

  }

cnf_directive_read_finalize:
  if (acc->len) {
    cnf_directive_append(output, acc->dat, acc->len);
    if (cnf_errno) goto cnf_directive_read_error;
  }
  buf_clear(acc);
  cnf_hook_free(acc);
  if (buf_window) buf_set_allocator(_buf_realloc, _buf_free);
  if (!output->name) {
    cnf_hook_free(output);
    return NULL;
  }
  return output;

cnf_directive_read_error:
  if (output) cnf_directive_free(output);
  if (acc) { buf_clear(acc); cnf_hook_free(acc); }
  if (buf_window) buf_set_allocator(_buf_realloc, _buf_free);
  return NULL;
}
// }}}

#ifdef __cplusplus
} // extern "C"
#endif

// vim:fdm=marker:fdl=0
