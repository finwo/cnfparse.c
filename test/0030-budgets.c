#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assert.h"
#include "cnfparse.h"
#include "cnfparse_registry.h"

static FILE *open_string(const char *text) {
  FILE *fd = tmpfile();
  if (!fd) return NULL;
  fwrite(text, 1, strlen(text), fd);
  rewind(fd);
  return fd;
}

static void reset_budgets(void) {
  cnf_max_arg_len = 0;
  cnf_max_argc = 0;
  cnf_max_octets = 0;
}

struct parse_log {
  int alpha_count;
  char alpha_arg0[64];
};

static struct cnf_directive *alpha_handler(FILE *fd,
    struct cnf_directive *directive, void *udata_reg, void *udata_parse) {
  (void)fd;
  (void)udata_reg;
  struct parse_log *log = udata_parse;
  log->alpha_count++;
  if (directive->argc) {
    snprintf(log->alpha_arg0, sizeof(log->alpha_arg0), "%s", directive->argv[0]);
  } else {
    log->alpha_arg0[0] = '\0';
  }
  return NULL;
}

static void test_arg_len_budget(void) {
  reset_budgets();
  cnf_max_arg_len = 4;

  FILE *fd = open_string("abcd e\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *directive = cnf_directive_read(fd);
  ASSERT("name at the limit passes", directive != NULL);
  ASSERT("read is clean", cnf_errno == 0);
  ASSERT_STRING_EQUALS("abcd", directive->name);
  ASSERT_EQUALS(1, (int)directive->argc);
  ASSERT_STRING_EQUALS("e", directive->argv[0]);
  cnf_directive_free(directive);
  fclose(fd);

  fd = open_string("abcde e\n");
  ASSERT("open_string succeeds", fd != NULL);
  ASSERT("over-long name fails", cnf_directive_read(fd) == NULL);
  ASSERT("over-long name is E2BIG", cnf_errno == E2BIG);
  fclose(fd);

  fd = open_string("a bcdef\n");
  ASSERT("open_string succeeds", fd != NULL);
  ASSERT("over-long argument fails", cnf_directive_read(fd) == NULL);
  ASSERT("over-long argument is E2BIG", cnf_errno == E2BIG);
  fclose(fd);

  fd = open_string("a \"bc\\nde\"\n");
  ASSERT("open_string succeeds", fd != NULL);
  ASSERT("over-long unescaped value fails", cnf_directive_read(fd) == NULL);
  ASSERT("unescaped length is counted", cnf_errno == E2BIG);
  fclose(fd);

  reset_budgets();
}

static void test_argc_budget(void) {
  reset_budgets();
  cnf_max_argc = 2;

  FILE *fd = open_string("a b c\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *directive = cnf_directive_read(fd);
  ASSERT("argc at the limit passes", directive != NULL);
  ASSERT("read is clean", cnf_errno == 0);
  ASSERT_STRING_EQUALS("a", directive->name);
  ASSERT_EQUALS(2, (int)directive->argc);
  ASSERT_STRING_EQUALS("b", directive->argv[0]);
  ASSERT_STRING_EQUALS("c", directive->argv[1]);
  cnf_directive_free(directive);
  fclose(fd);

  fd = open_string("a b c d\n");
  ASSERT("open_string succeeds", fd != NULL);
  ASSERT("over-limit argc fails", cnf_directive_read(fd) == NULL);
  ASSERT("over-limit argc is E2BIG", cnf_errno == E2BIG);
  fclose(fd);

  reset_budgets();
}

static void test_octet_budget(void) {
  reset_budgets();
  cnf_max_octets = 4;

  FILE *fd = open_string("abc\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *directive = cnf_directive_read(fd);
  ASSERT("read at the limit passes", directive != NULL);
  ASSERT("read is clean", cnf_errno == 0);
  ASSERT_STRING_EQUALS("abc", directive->name);
  cnf_directive_free(directive);
  fclose(fd);

  fd = open_string("abcd\n");
  ASSERT("open_string succeeds", fd != NULL);
  ASSERT("over-limit read fails", cnf_directive_read(fd) == NULL);
  ASSERT("over-limit read is E2BIG", cnf_errno == E2BIG);
  fclose(fd);

  reset_budgets();
}

static void test_defaults_are_unlimited(void) {
  reset_budgets();

  char line[512];
  size_t off = (size_t)snprintf(line, sizeof(line), "name ");
  for (int i = 0; i < 400; i++) line[off++] = 'a';
  line[off++] = '\n';
  line[off] = '\0';

  FILE *fd = open_string(line);
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *directive = cnf_directive_read(fd);
  ASSERT("400-byte argument passes by default", directive != NULL);
  ASSERT("read is clean", cnf_errno == 0);
  ASSERT_EQUALS(1, (int)directive->argc);
  ASSERT_EQUALS(400, (int)strlen(directive->argv[0]));
  cnf_directive_free(directive);
  fclose(fd);

  char many[1024];
  off = (size_t)snprintf(many, sizeof(many), "name");
  for (int i = 1; i <= 40; i++) {
    off += (size_t)snprintf(many + off, sizeof(many) - off, " a%d", i);
  }
  off += (size_t)snprintf(many + off, sizeof(many) - off, "\n");

  fd = open_string(many);
  ASSERT("open_string succeeds", fd != NULL);
  directive = cnf_directive_read(fd);
  ASSERT("40-argument line passes by default", directive != NULL);
  ASSERT("read is clean", cnf_errno == 0);
  ASSERT_EQUALS(40, (int)directive->argc);
  ASSERT_STRING_EQUALS("a1", directive->argv[0]);
  ASSERT_STRING_EQUALS("a40", directive->argv[39]);
  cnf_directive_free(directive);
  fclose(fd);

  reset_budgets();
}

static void test_registry_octet_budget(void) {
  reset_budgets();
  cnf_max_octets = 8;

  struct cnf_registry registry;
  struct parse_log log = { .alpha_count = 0 };
  cnf_registry_init(&registry);
  cnf_registry_register(&registry, "alpha", alpha_handler, NULL);
  ASSERT("register is clean", cnf_errno == 0);

  FILE *fd = open_string("alpha 1\nabcdefgh\n");
  ASSERT("open_string succeeds", fd != NULL);
  ASSERT("parse stops with an error", cnf_registry_parse(&registry, fd, &log) == NULL);
  ASSERT("second read is E2BIG", cnf_errno == E2BIG);
  ASSERT_EQUALS(1, log.alpha_count);
  ASSERT_STRING_EQUALS("1", log.alpha_arg0);
  fclose(fd);

  cnf_registry_free(&registry);
  reset_budgets();
}

int main(int argc, const char *argv[]) {
  (void)argc;
  (void)argv;
  RUN(test_arg_len_budget);
  RUN(test_argc_budget);
  RUN(test_octet_budget);
  RUN(test_defaults_are_unlimited);
  RUN(test_registry_octet_budget);
  return TEST_REPORT();
}
