#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assert.h"
#include "cnfparse.h"

static FILE *open_string(const char *text) {
  FILE *fd = tmpfile();
  if (!fd) return NULL;
  fwrite(text, 1, strlen(text), fd);
  rewind(fd);
  return fd;
}

// interfaces(5): backslash-newline joins before tokenizing (config.c read_line)
static void test_join_keeps_word(void) {
  FILE *fd = open_string("foo\\\nbar\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *dir = cnf_directive_read(fd);
  ASSERT("joined mid-word yields one name", dir != NULL);
  ASSERT_STRING_EQUALS("foobar", dir->name);
  ASSERT_EQUALS((size_t)0, dir->argc);
  cnf_directive_free(dir);
  fclose(fd);
}

static void test_join_at_argument_boundary(void) {
  FILE *fd = open_string("bond-slaves eth0 \\\n    eth1 eth2\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *dir = cnf_directive_read(fd);
  ASSERT("joined directive parses", dir != NULL);
  ASSERT_STRING_EQUALS("bond-slaves", dir->name);
  ASSERT_EQUALS((size_t)3, dir->argc);
  ASSERT_STRING_EQUALS("eth0", dir->argv[0]);
  ASSERT_STRING_EQUALS("eth1", dir->argv[1]);
  ASSERT_STRING_EQUALS("eth2", dir->argv[2]);
  cnf_directive_free(dir);
  fclose(fd);
}

// read_line: b\\\\<LF>c -> "b\\c", one trailing backslash stripped (config.c)
static void test_double_backslash_keeps_one(void) {
  FILE *fd = open_string("a b\\\\\nc\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *dir = cnf_directive_read(fd);
  ASSERT("directive parses", dir != NULL);
  ASSERT_STRING_EQUALS("a", dir->name);
  ASSERT_EQUALS((size_t)1, dir->argc);
  ASSERT_STRING_EQUALS("b\\c", dir->argv[0]);
  cnf_directive_free(dir);
  fclose(fd);
}

// read_line: backslash not last octet before newline -> data (config.c)
static void test_backslash_before_space_is_data(void) {
  FILE *fd = open_string("a b\\ \nc\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *dir = cnf_directive_read(fd);
  ASSERT("directive parses", dir != NULL);
  ASSERT_STRING_EQUALS("a", dir->name);
  ASSERT_EQUALS((size_t)1, dir->argc);
  ASSERT_STRING_EQUALS("b\\", dir->argv[0]);
  cnf_directive_free(dir);
  struct cnf_directive *next = cnf_directive_read(fd);
  ASSERT("next line is its own directive", next != NULL);
  ASSERT_STRING_EQUALS("c", next->name);
  cnf_directive_free(next);
  fclose(fd);
}

static void test_join_inside_dquote(void) {
  FILE *fd = open_string("key \"ab\\\ncd\"\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *dir = cnf_directive_read(fd);
  ASSERT("directive parses", dir != NULL);
  ASSERT_STRING_EQUALS("key", dir->name);
  ASSERT_EQUALS((size_t)1, dir->argc);
  ASSERT_STRING_EQUALS("abcd", dir->argv[0]);
  cnf_directive_free(dir);
  fclose(fd);
}

static void test_join_inside_squote(void) {
  FILE *fd = open_string("key 'ab\\\ncd'\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *dir = cnf_directive_read(fd);
  ASSERT("directive parses", dir != NULL);
  ASSERT_STRING_EQUALS("key", dir->name);
  ASSERT_EQUALS((size_t)1, dir->argc);
  ASSERT_STRING_EQUALS("abcd", dir->argv[0]);
  cnf_directive_free(dir);
  fclose(fd);
}

// read_line: join precedes comment handling (config.c)
static void test_join_inside_comment(void) {
  FILE *fd = open_string("# head \\\n tail\ndirective\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *dir = cnf_directive_read(fd);
  ASSERT("directive parses", dir != NULL);
  ASSERT_STRING_EQUALS("directive", dir->name);
  cnf_directive_free(dir);
  fclose(fd);
}

static void test_join_chain(void) {
  FILE *fd = open_string("a\\\n\\\nb\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *dir = cnf_directive_read(fd);
  ASSERT("directive parses", dir != NULL);
  ASSERT_STRING_EQUALS("ab", dir->name);
  cnf_directive_free(dir);
  fclose(fd);
}

// read_line: '\\r' before newline blocks the join (config.c)
static void test_crlf_backslash_does_not_join(void) {
  FILE *fd = open_string("a b\\\r\nc\n");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *dir = cnf_directive_read(fd);
  ASSERT("directive parses", dir != NULL);
  ASSERT_STRING_EQUALS("a", dir->name);
  ASSERT_EQUALS((size_t)1, dir->argc);
  ASSERT_STRING_EQUALS("b\\", dir->argv[0]);
  cnf_directive_free(dir);
  struct cnf_directive *next = cnf_directive_read(fd);
  ASSERT("next line is its own directive", next != NULL);
  ASSERT_STRING_EQUALS("c", next->name);
  cnf_directive_free(next);
  fclose(fd);
}

// read_line: backslash at EOF stays data (config.c)
static void test_backslash_at_eof_is_data(void) {
  FILE *fd = open_string("a b\\");
  ASSERT("open_string succeeds", fd != NULL);
  struct cnf_directive *dir = cnf_directive_read(fd);
  ASSERT("directive parses", dir != NULL);
  ASSERT_STRING_EQUALS("a", dir->name);
  ASSERT_EQUALS((size_t)1, dir->argc);
  ASSERT_STRING_EQUALS("b\\", dir->argv[0]);
  cnf_directive_free(dir);
  ASSERT("EOF returns NULL", cnf_directive_read(fd) == NULL);
  fclose(fd);
}

int main(void) {
  RUN(test_join_keeps_word);
  RUN(test_join_at_argument_boundary);
  RUN(test_double_backslash_keeps_one);
  RUN(test_backslash_before_space_is_data);
  RUN(test_join_inside_dquote);
  RUN(test_join_inside_squote);
  RUN(test_join_inside_comment);
  RUN(test_join_chain);
  RUN(test_crlf_backslash_does_not_join);
  RUN(test_backslash_at_eof_is_data);
  return TEST_REPORT();
}
