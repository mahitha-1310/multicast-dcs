#include <bpf/libbpf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <net/if.h>
#include "../common/util.h"

int main(int argc, char *argv[])
{
    if (argc < 2)
    {
        fprintf(stderr, "Usage: %s <config_file>\n", argv[0]);
        return 1;
    }

    const char *config_file = argv[1];

    char *map_path = get_value_from_config(config_file, "BPF_MAP_PATH");
    if (!map_path)
    {
        perror("Error: BPF_MAP_PATH not found in config file.\n");
        return 1;
    }

    int map_fd = bpf_obj_get(map_path);
    if (map_fd < 0)
    {
        perror("BPF map not found, creating it...");
        map_fd = create_bpf_map(map_path);
        if (map_fd < 0)
        {
            return 1;
        }
    }

    char *out_ifaces = get_value_from_config(config_file, "OUT_IFACES");
    if (!out_ifaces)
    {
        perror("Error: OUT_IFACES not found in config file.\n");
        return 1;
    }

    char *iface = strtok(out_ifaces, ",");
    int key = 0;

    while (iface)
    {
        int value = if_nametoindex(iface);
        if (value == 0)
        {
            fprintf(stderr, "Invalid interface name: %s\n", iface);
        }
        else if (bpf_map_update_elem(map_fd, &key, &value, BPF_ANY) < 0)
        {
            perror("Failed to update BPF map");
        }
        else
        {
            printf("Added interface %s (index: %d) to BPF map.\n", iface, value);
        }

        iface = strtok(NULL, ",");
        key++;
    }

    printf("BPF map populated successfully from config.\n");
    return 0;
}
