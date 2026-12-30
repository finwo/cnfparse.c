#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assert.h"
#include "cnfparse.h"

extern int cnf_test_state;

static FILE *open_string(const char *text) {
  FILE *fd = tmpfile();
  if (!fd) return NULL;
  fwrite(text, 1, strlen(text), fd);
  rewind(fd);
  return fd;
}

static void test_invalid_state_reports_eproto(void) {
  ASSERT("test seam is disabled by default", cnf_test_state == 0);

  FILE *fd = open_string("anything goes\n");
  ASSERT("open_string succeeds", fd != NULL);
  cnf_test_state = 99;
  ASSERT("forced state returns NULL", cnf_directive_read(fd) == NULL);
  ASSERT("forced state is EPROTO", cnf_errno == EPROTO);
  ASSERT("forced state has a message", cnf_errmsg != NULL);
  cnf_test_state = 0;
  fclose(fd);
}

static void test_no_lasting_corruption(void) {
  FILE *fd = open_string("clean input\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *directive = cnf_directive_read(fd);
  ASSERT("read after state error succeeds", directive != NULL);
  ASSERT("read after state error is clean", cnf_errno == 0);
  ASSERT_STRING_EQUALS("clean", directive->name);
  ASSERT_EQUALS(1, (int)directive->argc);
  ASSERT_STRING_EQUALS("input", directive->argv[0]);
  cnf_directive_free(directive);
  fclose(fd);
}

static void test_eof_still_clean(void) {
  FILE *fd = open_string("x\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *directive = cnf_directive_read(fd);
  ASSERT("read succeeds", directive != NULL);
  cnf_directive_free(directive);
  ASSERT("EOF returns NULL", cnf_directive_read(fd) == NULL);
  ASSERT("EOF is not an error", cnf_errno == 0);
  fclose(fd);
}

static void test_process_reached_the_end(void) {
  ASSERT("process reached the end", 1);
}

int main(int argc, const char *argv[]) {
  (void)argc;
  (void)argv;
  RUN(test_invalid_state_reports_eproto);
  RUN(test_no_lasting_corruption);
  RUN(test_eof_still_clean);
  RUN(test_process_reached_the_end);
  return TEST_REPORT();
}
