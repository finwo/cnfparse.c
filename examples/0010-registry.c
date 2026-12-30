// strdup and strcasecmp are POSIX; declare the requirement for strict C99 TUs
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "cnfparse.h"
#include "cnfparse_registry.h"

#define MAX_INTERFACES 16

struct interface_config {
  char *name;
  char *address;
  long  mtu;
};

struct config {
  char *hostname;
  char *dns;
  struct interface_config interfaces[MAX_INTERFACES];
  size_t interface_count;
  struct interface_config *current;
};

struct cnf_registry interface_registry;

// interface_property_handler {{{
// One handler serves both properties of an interface block; it receives the
// whole directive, so it switches on the name it was called for
static struct cnf_directive *interface_property_handler(FILE *fd,
    struct cnf_directive *directive, void *udata_reg, void *udata_parse) {
  struct config *config = udata_parse;

  (void)fd;
  (void)udata_reg;

  if (!config->current) {
    fprintf(stderr, "%s: outside of an interface block\n", directive->name);
    exit(1);
  }

  if (strcasecmp(directive->name, "address") == 0) {
    free(config->current->address);
    config->current->address = strdup(directive->argv[0]);
  } else if (strcasecmp(directive->name, "mtu") == 0) {
    config->current->mtu = strtol(directive->argv[0], NULL, 10);
  }

  return NULL;
}
// }}}
// interface_wrapper {{{
// Opens an interface block: consumes the opener directive itself, then lets
// the sub-registry own the properties until it returns the first directive it
// does not support (the next interface or a root-level directive), which is
// handed straight back for re-dispatch at the root level
static struct cnf_directive *interface_wrapper(FILE *fd,
    struct cnf_directive *directive, void *udata_reg, void *udata_parse) {
  struct config *config = udata_parse;

  if (!directive->argc) {
    fprintf(stderr, "%s: missing interface name\n", directive->name);
    exit(1);
  }
  if (config->interface_count >= MAX_INTERFACES) {
    fprintf(stderr, "%s: too many interfaces\n", directive->name);
    exit(1);
  }

  config->current = &config->interfaces[config->interface_count++];
  config->current->name = strdup(directive->argv[0]);

  struct cnf_directive *leftover = cnf_registry_parse((struct cnf_registry *)udata_reg,
      fd, udata_parse);

  config->current = NULL;

  return leftover;
}
// }}}
// hostname_handler {{{
static struct cnf_directive *hostname_handler(FILE *fd,
    struct cnf_directive *directive, void *udata_reg, void *udata_parse) {
  struct config *config = udata_parse;

  (void)fd;
  (void)udata_reg;

  free(config->hostname);
  config->hostname = strdup(directive->argv[0]);

  return NULL;
}
// }}}
// dns_handler {{{
static struct cnf_directive *dns_handler(FILE *fd,
    struct cnf_directive *directive, void *udata_reg, void *udata_parse) {
  struct config *config = udata_parse;

  (void)fd;
  (void)udata_reg;

  free(config->dns);
  config->dns = strdup(directive->argv[0]);

  return NULL;
}
// }}}

static void usage(char *argv0) {
  printf("Usage:\n");
  printf("  %s --config <path>\n", argv0);
  printf("  %s --config=<path>\n", argv0);
  exit(0);
}

int main(int argc, char *argv[]) {
  char *path = NULL;
  struct config config;
  struct cnf_registry root_registry;

  memset(&config, 0, sizeof(struct config));
  cnf_registry_init(&root_registry);
  cnf_registry_init(&interface_registry);

  cnf_registry_register(&interface_registry, "address",
      interface_property_handler, NULL);
  cnf_registry_register(&interface_registry, "mtu",
      interface_property_handler, NULL);

  cnf_registry_register(&root_registry, "hostname", hostname_handler, NULL);
  cnf_registry_register(&root_registry, "dns", dns_handler, NULL);
  cnf_registry_register(&root_registry, "interface", interface_wrapper,
      &interface_registry);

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

  struct cnf_directive *leftover = cnf_registry_parse(&root_registry, fd,
      &config);
  if (leftover) {
    fprintf(stderr, "%s: unknown directive\n", leftover->name);
    cnf_directive_free(leftover);
  }

  printf("hostname: %s\n", config.hostname ? config.hostname : "(unset)");
  printf("dns:      %s\n", config.dns ? config.dns : "(unset)");
  for (size_t i = 0; i < config.interface_count; i++) {
    printf("interface %s: address=%s mtu=%ld\n",
      config.interfaces[i].name,
      config.interfaces[i].address ? config.interfaces[i].address : "(unset)",
      config.interfaces[i].mtu);
  }

  for (size_t i = 0; i < config.interface_count; i++) {
    free(config.interfaces[i].name);
    free(config.interfaces[i].address);
  }
  free(config.hostname);
  free(config.dns);

  cnf_registry_free(&root_registry);
  cnf_registry_free(&interface_registry);
  fclose(fd);

  return 0;
}
