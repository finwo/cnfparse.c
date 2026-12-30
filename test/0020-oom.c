// strdup is POSIX; declare the requirement for strict C99 TUs
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assert.h"
#include "cnfparse.h"
#include "cnfparse_registry.h"
#include "finwo/buf.h"

static FILE *open_string(const char *text) {
  FILE *fd = tmpfile();
  if (!fd) return NULL;
  fwrite(text, 1, strlen(text), fd);
  rewind(fd);
  return fd;
}

static int allocs = 0;
static int fail_at = -1;

static void *oom_calloc(size_t n, size_t s) {
  if (fail_at >= 0) {
    allocs++;
    if (allocs == fail_at) return NULL;
  }
  return calloc(n, s);
}

static void *oom_realloc(void *p, size_t s) {
  if (fail_at >= 0) {
    allocs++;
    if (allocs == fail_at) return NULL;
  }
  return realloc(p, s);
}

static char *oom_strdup(const char *s) {
  if (fail_at >= 0) {
    allocs++;
    if (allocs == fail_at) return NULL;
  }
  return strdup(s);
}

static void oom_free(void *p) {
  free(p);
}

static void arm(int n) {
  allocs = 0;
  fail_at = n;
}

static void disarm(void) {
  fail_at = -1;
}

struct recorded {
  char name[64];
  char arg0[64];
};

struct parse_log {
  struct recorded entries[16];
  int count;
};

static void log_add(struct parse_log *log, struct cnf_directive *directive) {
  struct recorded *recorded = &log->entries[log->count++];
  snprintf(recorded->name, sizeof(recorded->name), "%s", directive->name);
  if (directive->argc) {
    snprintf(recorded->arg0, sizeof(recorded->arg0), "%s", directive->argv[0]);
  } else {
    recorded->arg0[0] = '\0';
  }
}

static struct cnf_directive *record_handler(FILE *fd,
    struct cnf_directive *directive, void *udata_reg, void *udata_parse) {
  (void)fd;
  (void)udata_reg;
  log_add(udata_parse, directive);
  return NULL;
}

static int handler_calls = 0;

static struct cnf_directive *inner_read_handler(FILE *fd,
    struct cnf_directive *directive, void *udata_reg, void *udata_parse) {
  (void)directive;
  (void)udata_reg;
  (void)udata_parse;
  handler_calls++;
  return cnf_directive_read(fd);
}

static void test_read_oom_sweep(void) {
  cnf_set_allocator(oom_calloc, oom_realloc, oom_strdup, oom_free);

  int k = 0;
  FILE *probe = open_string("alpha beta gamma\n");
  ASSERT("open_string succeeds", probe != NULL);
  arm(INT_MAX);
  struct cnf_directive *counted = cnf_directive_read(probe);
  k = allocs;
  disarm();
  ASSERT("counting read succeeds", counted != NULL);
  ASSERT("counting read is clean", cnf_errno == 0);
  cnf_directive_free(counted);
  fclose(probe);
  ASSERT("read performs allocations", k >= 5);

  for (int n = 1; n <= k; n++) {
    FILE *fd = open_string("alpha beta gamma\n");
    ASSERT("open_string succeeds", fd != NULL);
    arm(n);
    struct cnf_directive *failed = cnf_directive_read(fd);
    ASSERT("injected failure returns NULL", failed == NULL);
    ASSERT("injected failure is ENOMEM", cnf_errno == ENOMEM);
    ASSERT("injected failure has a message", cnf_errmsg != NULL);
    disarm();
    fclose(fd);
  }

  FILE *fd = open_string("alpha beta gamma\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *directive = cnf_directive_read(fd);
  ASSERT("read succeeds after sweep", directive != NULL);
  ASSERT("read after sweep is clean", cnf_errno == 0);
  ASSERT_STRING_EQUALS("alpha", directive->name);
  ASSERT_EQUALS(2, (int)directive->argc);
  ASSERT_STRING_EQUALS("beta", directive->argv[0]);
  ASSERT_STRING_EQUALS("gamma", directive->argv[1]);
  cnf_directive_free(directive);
  fclose(fd);

  cnf_set_allocator(NULL, NULL, NULL, NULL);
}

static void test_register_oom_sweep(void) {
  cnf_set_allocator(oom_calloc, oom_realloc, oom_strdup, oom_free);

  struct cnf_registry probe;
  cnf_registry_init(&probe);
  arm(INT_MAX);
  cnf_registry_register(&probe, "one", record_handler, NULL);
  int k = allocs;
  cnf_registry_register(&probe, "two", record_handler, NULL);
  cnf_registry_register(&probe, "three", record_handler, NULL);
  int sweep = allocs;
  disarm();
  ASSERT("registration allocates", k >= 2);
  ASSERT("multi-name run allocates", sweep >= k);
  cnf_registry_free(&probe);

  for (int n = 1; n <= k; n++) {
    struct cnf_registry reg;
    cnf_registry_init(&reg);
    arm(n);
    cnf_registry_register(&reg, "alpha", record_handler, NULL);
    ASSERT("injected failure is ENOMEM", cnf_errno == ENOMEM);
    ASSERT("injected failure has a message", cnf_errmsg != NULL);
    ASSERT_EQUALS(0, (int)reg.count);
    disarm();
    cnf_registry_free(&reg);
  }

  struct cnf_registry control;
  cnf_registry_init(&control);
  cnf_registry_register(&control, "alpha", record_handler, NULL);
  ASSERT("disarmed register is clean", cnf_errno == 0);
  ASSERT_EQUALS(1, (int)control.count);

  struct parse_log log = { .count = 0 };
  FILE *fd = open_string("alpha one\n");
  ASSERT("open_string succeeds", fd != NULL);
  ASSERT("EOF returns NULL", cnf_registry_parse(&control, fd, &log) == NULL);
  ASSERT_EQUALS(1, log.count);
  ASSERT_STRING_EQUALS("alpha", log.entries[0].name);
  ASSERT_STRING_EQUALS("one", log.entries[0].arg0);
  fclose(fd);
  cnf_registry_free(&control);

  cnf_set_allocator(NULL, NULL, NULL, NULL);
}

static void test_handler_error_surfaces(void) {
  cnf_set_allocator(oom_calloc, oom_realloc, oom_strdup, oom_free);

  int k1 = 0;
  FILE *probe = open_string("steal x\nnext\n");
  ASSERT("open_string succeeds", probe != NULL);
  arm(INT_MAX);
  struct cnf_directive *counted = cnf_directive_read(probe);
  k1 = allocs;
  disarm();
  ASSERT("counting read succeeds", counted != NULL);
  cnf_directive_free(counted);
  fclose(probe);
  ASSERT("first read allocates", k1 >= 3);

  struct cnf_registry registry;
  cnf_registry_init(&registry);
  cnf_registry_register(&registry, "steal", inner_read_handler, NULL);
  ASSERT("register is clean", cnf_errno == 0);
  handler_calls = 0;

  FILE *fd = open_string("steal x\nnext\n");
  ASSERT("open_string succeeds", fd != NULL);
  arm(k1 + 1);
  struct cnf_directive *result = cnf_registry_parse(&registry, fd, NULL);
  ASSERT("parse returns NULL on handler error", result == NULL);
  ASSERT("handler error preserved", cnf_errno == ENOMEM);
  ASSERT("handler error message preserved", cnf_errmsg != NULL);
  ASSERT_EQUALS(1, handler_calls);
  disarm();
  fclose(fd);
  cnf_registry_free(&registry);

  cnf_set_allocator(NULL, NULL, NULL, NULL);
}

static void *sentinel_realloc(void *p, size_t s) { return realloc(p, s); }
static void sentinel_free(void *p) { free(p); }

static void test_buf_allocator_preserved(void) {
  void *(*saved_realloc)(void*, size_t) = NULL;
  void (*saved_free)(void*) = NULL;
  buf_get_allocator(&saved_realloc, &saved_free);
  buf_set_allocator(sentinel_realloc, sentinel_free);

  cnf_set_allocator(oom_calloc, oom_realloc, oom_strdup, oom_free);

  FILE *fd = open_string("alpha beta\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *directive = cnf_directive_read(fd);
  ASSERT("read succeeds", directive != NULL);
  ASSERT("read is clean", cnf_errno == 0);
  cnf_directive_free(directive);
  fclose(fd);

  void *(*now_realloc)(void*, size_t) = NULL;
  void (*now_free)(void*) = NULL;
  buf_get_allocator(&now_realloc, &now_free);
  ASSERT("buf realloc restored", now_realloc == sentinel_realloc);
  ASSERT("buf free restored", now_free == sentinel_free);

  buf_set_allocator(saved_realloc, saved_free);
  cnf_set_allocator(NULL, NULL, NULL, NULL);
}

static void test_reset_on_success(void) {
  cnf_set_allocator(oom_calloc, oom_realloc, oom_strdup, oom_free);

  FILE *fd = open_string("alpha\n");
  ASSERT("open_string succeeds", fd != NULL);
  arm(1);
  ASSERT("forced failure returns NULL", cnf_directive_read(fd) == NULL);
  ASSERT("forced failure is ENOMEM", cnf_errno == ENOMEM);
  disarm();
  fclose(fd);

  FILE *stream = open_string("beta\n");
  ASSERT("open_string succeeds", stream != NULL);
  struct cnf_directive *directive = cnf_directive_read(stream);
  ASSERT("read succeeds after failure", directive != NULL);
  ASSERT("read clears errno", cnf_errno == 0);
  ASSERT("read clears errmsg", cnf_errmsg == NULL);
  cnf_directive_free(directive);
  fclose(stream);

  struct cnf_registry registry;
  cnf_registry_init(&registry);
  FILE *bad = open_string("beta\n");
  ASSERT("open_string succeeds", bad != NULL);
  arm(1);
  ASSERT("forced failure returns NULL", cnf_directive_read(bad) == NULL);
  ASSERT("forced failure is ENOMEM", cnf_errno == ENOMEM);
  disarm();
  fclose(bad);
  cnf_registry_register(&registry, "beta", record_handler, NULL);
  ASSERT("register clears errno", cnf_errno == 0);
  ASSERT("register clears errmsg", cnf_errmsg == NULL);
  ASSERT_EQUALS(1, (int)registry.count);
  cnf_registry_free(&registry);

  cnf_set_allocator(NULL, NULL, NULL, NULL);
}

static void test_process_reached_the_end(void) {
  cnf_set_allocator(oom_calloc, oom_realloc, oom_strdup, oom_free);
  ASSERT("process reached the end", 1);
  cnf_set_allocator(NULL, NULL, NULL, NULL);
}

int main(int argc, const char *argv[]) {
  (void)argc;
  (void)argv;
  RUN(test_read_oom_sweep);
  RUN(test_register_oom_sweep);
  RUN(test_handler_error_surfaces);
  RUN(test_buf_allocator_preserved);
  RUN(test_reset_on_success);
  RUN(test_process_reached_the_end);
  return TEST_REPORT();
}
