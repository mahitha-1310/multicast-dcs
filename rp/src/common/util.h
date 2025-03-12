#ifndef UTIL_H
#define UTIL_H
#include <bpf/bpf.h>
#include <linux/bpf.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/syscall.h>
#include <stdio.h>
#include <string.h>

#define MAX_LINE_LENGTH 512

static inline char *get_value_from_config(const char *filename, const char *key)
{
  static char value[MAX_LINE_LENGTH];
  FILE *file = fopen(filename, "r");
  if (!file)
  {
    perror("Failed to open config file");
    return NULL;
  }

  while (fgets(value, sizeof(value), file))
  {
    char *eq = strchr(value, '=');
    if (eq)
    {
      *eq = '\0';
      if (strcmp(value, key) == 0)
      {
        fclose(file);
        return eq + 1;
      }
    }
  }

  fclose(file);
  return NULL;
}

static inline int create_bpf_map(const char *map_path)
{
  int fd;
  union bpf_attr attr;

  memset(&attr, 0, sizeof(attr));

  attr.map_type = BPF_MAP_TYPE_DEVMAP;
  attr.key_size = sizeof(__u32);
  attr.value_size = sizeof(__u32);
  attr.max_entries = 256;
  attr.map_flags = BPF_F_MMAPABLE;
  strncpy((char *)attr.map_name, "rp_forward_map", BPF_OBJ_NAME_LEN - 1);

  // Create the map with the syscall for th __NR_bpf which is the ID of the bpf systemcall
  fd = syscall(__NR_bpf, BPF_MAP_CREATE, &attr, sizeof(attr));
  if (fd < 0)
  {
    perror("Failed to create BPF map");
    return -1;
  }

  if (bpf_obj_pin(fd, map_path) < 0)
  {
    perror("Failed to pin BPF map");
    close(fd);
    return -1;
  }

  printf("Created and pinned BPF map at: %s\n", map_path);
  return fd;
}

#endif
