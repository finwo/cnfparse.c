#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assert.h"
#include "cnfparse.h"
#include "cnfparse_registry.h"

struct recorded {
  char name[64];
  char arg0[64];
};

struct parse_log {
  struct recorded entries[16];
  int count;
};

static FILE *open_string(const char *text) {
  FILE *fd = tmpfile();
  if (!fd) return NULL;
  fwrite(text, 1, strlen(text), fd);
  rewind(fd);
  return fd;
}

static void log_add(struct parse_log *log, struct cnf_directive *directive,
    const char *marker) {
  struct recorded *recorded = &log->entries[log->count++];
  snprintf(recorded->name, sizeof(recorded->name), "%s", directive->name);
  if (marker) {
    snprintf(recorded->arg0, sizeof(recorded->arg0), "%s", marker);
  } else if (directive->argc) {
    snprintf(recorded->arg0, sizeof(recorded->arg0), "%s", directive->argv[0]);
  } else {
    recorded->arg0[0] = '\0';
  }
}

static struct cnf_directive *record_handler(FILE *fd,
    struct cnf_directive *directive, void *udata_reg, void *udata_parse) {
  (void)fd;
  log_add(udata_parse, directive, udata_reg);
  return NULL;
}

static struct cnf_directive *steal_handler(FILE *fd,
    struct cnf_directive *directive, void *udata_reg, void *udata_parse) {
  (void)udata_reg;
  log_add(udata_parse, directive, NULL);
  return cnf_directive_read(fd);
}

struct live_parse {
  struct parse_log log;
  struct cnf_registry *registry;
};

static struct cnf_directive *load_handler(FILE *fd,
    struct cnf_directive *directive, void *udata_reg, void *udata_parse) {
  struct live_parse *live = udata_parse;
  (void)fd;
  (void)udata_reg;
  log_add(&live->log, directive, NULL);
  cnf_registry_register(live->registry, "plugin", record_handler, NULL);
  return NULL;
}

static struct cnf_registry block_registry;

static struct cnf_directive *block_wrapper(FILE *fd,
    struct cnf_directive *directive, void *udata_reg, void *udata_parse) {
  log_add(udata_parse, directive, NULL);
  return cnf_registry_parse((struct cnf_registry *)udata_reg, fd, udata_parse);
}

static void test_flat_dispatch_order(void) {
  struct cnf_registry registry;
  struct parse_log log = { .count = 0 };
  cnf_registry_init(&registry);
  cnf_registry_register(&registry, "alpha", record_handler, NULL);
  cnf_registry_register(&registry, "beta", record_handler, NULL);

  FILE *fd = open_string("alpha one\nbeta two\nalpha three\n");
  ASSERT("open_string succeeds", fd != NULL);
  ASSERT("EOF returns NULL", cnf_registry_parse(&registry, fd, &log) == NULL);
  ASSERT_EQUALS(3, log.count);
  ASSERT_STRING_EQUALS("alpha", log.entries[0].name);
  ASSERT_STRING_EQUALS("one", log.entries[0].arg0);
  ASSERT_STRING_EQUALS("beta", log.entries[1].name);
  ASSERT_STRING_EQUALS("two", log.entries[1].arg0);
  ASSERT_STRING_EQUALS("alpha", log.entries[2].name);
  ASSERT_STRING_EQUALS("three", log.entries[2].arg0);

  fclose(fd);
  cnf_registry_free(&registry);
}

static void test_unknown_directive_returned(void) {
  struct cnf_registry registry;
  struct parse_log log = { .count = 0 };
  cnf_registry_init(&registry);
  cnf_registry_register(&registry, "alpha", record_handler, NULL);

  FILE *fd = open_string("alpha\nzulu nine\nbeta\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *leftover = cnf_registry_parse(&registry, fd, &log);
  ASSERT("unsupported directive returned", leftover != NULL);
  ASSERT_STRING_EQUALS("zulu", leftover->name);
  ASSERT_EQUALS(1, leftover->argc);
  ASSERT_STRING_EQUALS("nine", leftover->argv[0]);
  ASSERT_EQUALS(1, log.count);

  cnf_directive_free(leftover);
  fclose(fd);
  cnf_registry_free(&registry);
}

static void test_handoff_redispatch(void) {
  struct cnf_registry registry;
  struct parse_log log = { .count = 0 };
  cnf_registry_init(&registry);
  cnf_registry_register(&registry, "steal", steal_handler, NULL);
  cnf_registry_register(&registry, "leaf", record_handler, NULL);

  FILE *fd = open_string("steal\nleaf one\n");
  ASSERT("open_string succeeds", fd != NULL);
  ASSERT("EOF returns NULL", cnf_registry_parse(&registry, fd, &log) == NULL);
  ASSERT_EQUALS(2, log.count);
  ASSERT_STRING_EQUALS("steal", log.entries[0].name);
  ASSERT_STRING_EQUALS("leaf", log.entries[1].name);
  ASSERT_STRING_EQUALS("one", log.entries[1].arg0);

  fclose(fd);
  cnf_registry_free(&registry);
}

static void test_handoff_unknown(void) {
  struct cnf_registry registry;
  struct parse_log log = { .count = 0 };
  cnf_registry_init(&registry);
  cnf_registry_register(&registry, "steal", steal_handler, NULL);

  FILE *fd = open_string("steal\nzulu\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *leftover = cnf_registry_parse(&registry, fd, &log);
  ASSERT("unsupported return directive surfaces to caller", leftover != NULL);
  ASSERT_STRING_EQUALS("zulu", leftover->name);
  ASSERT_EQUALS(1, log.count);

  cnf_directive_free(leftover);
  fclose(fd);
  cnf_registry_free(&registry);
}

static void test_wrapper_subregistry(void) {
  struct cnf_registry registry;
  struct parse_log log = { .count = 0 };
  cnf_registry_init(&registry);
  cnf_registry_init(&block_registry);
  cnf_registry_register(&block_registry, "prop", record_handler, NULL);
  cnf_registry_register(&registry, "hostname", record_handler, NULL);
  cnf_registry_register(&registry, "dns", record_handler, NULL);
  cnf_registry_register(&registry, "block", block_wrapper, &block_registry);

  FILE *fd = open_string("hostname r1\nblock\nprop a\nprop b\ndns x\n");
  ASSERT("open_string succeeds", fd != NULL);
  ASSERT("EOF returns NULL", cnf_registry_parse(&registry, fd, &log) == NULL);
  ASSERT_EQUALS(5, log.count);
  ASSERT_STRING_EQUALS("hostname", log.entries[0].name);
  ASSERT_STRING_EQUALS("block", log.entries[1].name);
  ASSERT_STRING_EQUALS("prop", log.entries[2].name);
  ASSERT_STRING_EQUALS("a", log.entries[2].arg0);
  ASSERT_STRING_EQUALS("prop", log.entries[3].name);
  ASSERT_STRING_EQUALS("b", log.entries[3].arg0);
  ASSERT_STRING_EQUALS("dns", log.entries[4].name);
  ASSERT_STRING_EQUALS("x", log.entries[4].arg0);

  fclose(fd);
  cnf_registry_free(&registry);
  cnf_registry_free(&block_registry);
}

static void test_strcasecmp_matching(void) {
  struct cnf_registry registry;
  struct parse_log log = { .count = 0 };
  cnf_registry_init(&registry);
  cnf_registry_register(&registry, "FOO", record_handler, NULL);

  FILE *fd = open_string("foo bar\n");
  ASSERT("open_string succeeds", fd != NULL);
  ASSERT("EOF returns NULL", cnf_registry_parse(&registry, fd, &log) == NULL);
  ASSERT_EQUALS(1, log.count);
  ASSERT_STRING_EQUALS("foo", log.entries[0].name);

  fclose(fd);
  cnf_registry_free(&registry);
}

static void test_duplicate_registration(void) {
  char udata_first[] = "first";
  char udata_second[] = "second";
  struct cnf_registry registry;
  struct parse_log log = { .count = 0 };
  cnf_registry_init(&registry);
  cnf_registry_register(&registry, "foo", record_handler, udata_first);
  cnf_registry_register(&registry, "FOO", record_handler, udata_second);
  ASSERT_EQUALS(1, registry.count);

  FILE *fd = open_string("foo\n");
  ASSERT("open_string succeeds", fd != NULL);
  ASSERT("EOF returns NULL", cnf_registry_parse(&registry, fd, &log) == NULL);
  ASSERT_EQUALS(1, log.count);
  ASSERT_STRING_EQUALS("first", log.entries[0].arg0);

  fclose(fd);
  cnf_registry_free(&registry);
}

static void test_live_registration(void) {
  struct cnf_registry registry;
  struct live_parse live;
  cnf_registry_init(&registry);
  live.log.count = 0;
  live.registry = &registry;
  cnf_registry_register(&registry, "load", load_handler, NULL);

  FILE *fd = open_string("load\nplugin now\n");
  ASSERT("open_string succeeds", fd != NULL);
  ASSERT("EOF returns NULL", cnf_registry_parse(&registry, fd, &live) == NULL);
  ASSERT_EQUALS(2, live.log.count);
  ASSERT_STRING_EQUALS("load", live.log.entries[0].name);
  ASSERT_STRING_EQUALS("plugin", live.log.entries[1].name);
  ASSERT_STRING_EQUALS("now", live.log.entries[1].arg0);

  fclose(fd);
  cnf_registry_free(&registry);
}

int main(int argc, const char *argv[]) {
  (void)argc;
  (void)argv;
  RUN(test_flat_dispatch_order);
  RUN(test_unknown_directive_returned);
  RUN(test_handoff_redispatch);
  RUN(test_handoff_unknown);
  RUN(test_wrapper_subregistry);
  RUN(test_strcasecmp_matching);
  RUN(test_duplicate_registration);
  RUN(test_live_registration);
  return TEST_REPORT();
}
