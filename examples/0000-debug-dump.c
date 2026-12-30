#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cnfparse.h"

static void usage(char *argv0) {
  printf("Usage:\n");
  printf("  %s --config <path>\n", argv0);
  printf("  %s --config=<path>\n", argv0);
  exit(0);
}

int main(int argc, char *argv[]) {
  char *path = NULL;

  // Handle params
  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--config") == 0) {
      if (i + 1 >= argc) { usage(argv[0]); }
      path = argv[++i];
    } else if (strncmp(argv[i], "--config=", 9) == 0) {
      path = argv[i] + 9;
    } else {
      usage(argv[0]);
    }
  }
  if (!path) {
    usage(argv[0]);
  }

  FILE *fd = fopen(path, "r");
  if (!fd) {
    fprintf(stderr, "%s: cannot open\n", path);
    exit(1);
  }

  while(1) {
    struct cnf_directive *directive = cnf_directive_read(fd);
    if (!directive) break;
    printf("directive:");
    if (directive->name) printf(" name=%s", directive->name);
    printf(" argc=%zu", directive->argc);
    for(size_t i = 0; i < directive->argc ; i++ ) {
      printf(" argv[%zu]=[%s]", i, directive->argv[i]);
    }
    printf("\n");
    cnf_directive_free(directive);
  }

  return 42;
}
