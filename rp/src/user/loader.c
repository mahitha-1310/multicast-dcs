#define _GNU_SOURCE
#include <bpf/bpf.h>
#include <bpf/libbpf.h>
#include <xdp/libxdp.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <net/if.h>
#include <string.h>
#include <ctype.h>
#include <signal.h>
#include <unistd.h>
#include <ifaddrs.h>
#include <sys/socket.h>
#include <sys/types.h>
#include "../common/util.h"

#define XDP_MODE XDP_MODE_SKB
#define MAX_INTERFACES 64

static struct xdp_program *global_prog = NULL;
static int *global_ifindices = NULL;
static int global_iface_count = 0;

static void detach_and_exit_on_signal(int code)
{
    if (global_prog && global_ifindices)
    {
        printf("\nDetaching XDP from all interfaces...\n");
        for (int i = 0; i < global_iface_count; i++)
        {
            if (global_ifindices[i] > 0)
            {
                printf("Detaching from ifindex %d\n", global_ifindices[i]);
                xdp_program__detach(global_prog, global_ifindices[i], XDP_MODE, 0);
            }
        }
    }

    if (global_prog)
        xdp_program__close(global_prog);

    if (global_ifindices)
        free(global_ifindices);

    exit(code);
}

static void signal_handler(int sig)
{
    printf("\nReceived signal %d\n", sig);
    detach_and_exit_on_signal(0);
}

static int setup_signal_handlers(void)
{
    if (signal(SIGINT, signal_handler) == SIG_ERR ||
        signal(SIGTERM, signal_handler) == SIG_ERR)
    {
        perror("Failed to setup signal handlers");
        return -1;
    }
    return 0;
}

static int count_interfaces(char **ifaces)
{
    int count = 0;
    while (ifaces && ifaces[count])
        count++;
    return count;
}

// fallback to all interfaces except lo
static char **get_all_interfaces()
{
    struct ifaddrs *ifaddr, *ifa;
    char **list = calloc(MAX_INTERFACES + 1, sizeof(char *));
    int count = 0;

    if (getifaddrs(&ifaddr) == -1)
    {
        perror("getifaddrs failed");
        return NULL;
    }

    for (ifa = ifaddr; ifa && count < MAX_INTERFACES; ifa = ifa->ifa_next)
    {
        if (!ifa->ifa_name || !(ifa->ifa_flags & IFF_UP) || (ifa->ifa_flags & IFF_LOOPBACK))
            continue;

        int already_added = 0;
        for (int j = 0; j < count; j++)
        {
            if (strcmp(list[j], ifa->ifa_name) == 0)
            {
                already_added = 1;
                break;
            }
        }

        if (!already_added)
        {
            list[count++] = strdup(ifa->ifa_name);
        }
    }

    freeifaddrs(ifaddr);
    list[count] = NULL;
    return list;
}

static int validate_config_values(const char *xdp_prog_path, const char *xdp_section)
{
    if (!xdp_prog_path || strlen(xdp_prog_path) == 0)
    {
        fprintf(stderr, "Error: XDP_PROG_PATH is missing or empty\n");
        return -1;
    }

    if (!xdp_section || strlen(xdp_section) == 0)
    {
        fprintf(stderr, "Error: XDP_SECTION is missing or empty\n");
        return -1;
    }

    if (access(xdp_prog_path, R_OK) != 0)
    {
        fprintf(stderr, "Error: Cannot read XDP program file: %s\n", xdp_prog_path);
        perror("access");
        return -1;
    }

    return 0;
}

int main(int argc, char *argv[])
{
    int successful_attachments = 0;

    if (argc < 2)
    {
        fprintf(stderr, "Usage: %s <config_file>\n", argv[0]);
        return 1;
    }

    if (setup_signal_handlers() < 0)
        return 1;

    const char *config_file = argv[1];
    char *xdp_prog_path = get_value_from_config(config_file, "XDP_PROG_PATH");
    char *xdp_section = get_value_from_config(config_file, "XDP_SECTION");
    char **ifaces = get_list_from_config(config_file, "IN_IFACES");

    if (validate_config_values(xdp_prog_path, xdp_section) < 0)
        return 1;

    if (!ifaces || !ifaces[0])
    {
        printf("IN_IFACES not defined — using all active interfaces...\n");
        ifaces = get_all_interfaces();
        if (!ifaces || !ifaces[0])
        {
            fprintf(stderr, "Error: No usable interfaces found\n");
            return 1;
        }
    }

    global_iface_count = count_interfaces(ifaces);
    global_ifindices = calloc(global_iface_count, sizeof(int));
    if (!global_ifindices)
    {
        fprintf(stderr, "Error: Failed to allocate memory\n");
        return 1;
    }

    printf("Configuration loaded:\n");
    printf("  XDP Program: %s\n", xdp_prog_path);
    printf("  XDP Section: %s\n", xdp_section);
    printf("  Interfaces (%d):\n", global_iface_count);
    for (int i = 0; ifaces[i]; i++)
        printf("    %d: %s\n", i, ifaces[i]);
    printf("\n");

    global_prog = xdp_program__open_file(xdp_prog_path, xdp_section, NULL);
    if (!global_prog)
    {
        fprintf(stderr, "Failed to open XDP program from %s (section: %s)\n",
                xdp_prog_path, xdp_section);
        perror("xdp_program__open_file");
        free(global_ifindices);
        return 1;
    }

    printf("XDP program loaded successfully.\n");

    for (int i = 0; ifaces[i]; i++)
    {
        const char *iface = ifaces[i];
        int ifindex = if_nametoindex(iface);

        if (ifindex == 0)
        {
            fprintf(stderr, "Warning: Invalid interface name: %s (skipping)\n", iface);
            continue;
        }

        printf("Attaching to %s (ifindex: %d)... ", iface, ifindex);
        fflush(stdout);

        if (xdp_program__attach(global_prog, ifindex, XDP_MODE, 0) < 0)
        {
            fprintf(stderr, "FAILED: %s\n", strerror(errno));
            continue;
        }

        global_ifindices[i] = ifindex;
        successful_attachments++;
    }

    if (successful_attachments == 0)
    {
        fprintf(stderr, "Error: XDP program was not attached to any interface.\n");
        xdp_program__close(global_prog);
        free(global_ifindices);
        return 1;
    }

    printf("\nXDP program attached to %d/%d interfaces.\n", successful_attachments, global_iface_count);

    return 0;
}
