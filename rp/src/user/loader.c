#include <bpf/bpf.h>
#include <bpf/libbpf.h>
#include <xdp/libxdp.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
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

    char *xdp_prog_path = get_value_from_config(config_file, "XDP_PROG_PATH");
    char *xdp_section = get_value_from_config(config_file, "XDP_SECTION");
    char *in_iface = get_value_from_config(config_file, "IN_IFACE");

    if (!xdp_prog_path || !xdp_section || !in_iface)
    {
        fprintf(stderr, "Error: Missing configuration values.\n");
        return 1;
    }

    // Get interface index
    int ifindex = if_nametoindex(in_iface);
    if (ifindex == 0)
    {
        perror("Invalid interface name");
        return 1;
    }

    // Load XDP program
    struct xdp_program *prog = xdp_program__open_file(xdp_prog_path, xdp_section, NULL);
    if (!prog)
    {
        perror("Failed to open XDP program");
        return 1;
    }

    // Attach XDP program to interface
    if (xdp_program__attach(prog, ifindex, XDP_MODE_SKB, 0) < 0)
    {
        perror("Failed to attach XDP program");
        xdp_program__close(prog);
        return 1;
    }

    printf("XDP program successfully attached to %s (ifindex: %d)\n", in_iface, ifindex);
    return 0;
}
