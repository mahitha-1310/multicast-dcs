#define _GNU_SOURCE
#include <bpf/bpf.h>
#include <bpf/libbpf.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <string.h>
#include <ctype.h>
#include <signal.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <net/if.h>
#include <linux/if_link.h>
#include <ifaddrs.h>
#include "../common/util.h"

static struct bpf_object *global_obj = NULL;
static struct bpf_program *global_prog = NULL;

static void cleanup_and_exit(int code)
{
    if (global_obj)
        bpf_object__close(global_obj);
    exit(code);
}

static char **get_all_interfaces(void)
{
    struct ifaddrs *ifaddrs_ptr, *ifa;
    char **interfaces = malloc(sizeof(char *) * 64);
    int count = 0;

    if (!interfaces)
        return NULL;

    if (getifaddrs(&ifaddrs_ptr) == -1)
    {
        free(interfaces);
        return NULL;
    }

    for (ifa = ifaddrs_ptr; ifa != NULL && count < 63; ifa = ifa->ifa_next)
    {
        if (!(ifa->ifa_flags & IFF_UP) || (ifa->ifa_flags & IFF_LOOPBACK))
            continue;

        int exists = 0;
        for (int i = 0; i < count; i++)
        {
            if (strcmp(interfaces[i], ifa->ifa_name) == 0)
            {
                exists = 1;
                break;
            }
        }

        if (!exists)
        {
            interfaces[count] = strdup(ifa->ifa_name);
            count++;
        }
    }

    interfaces[count] = NULL;
    freeifaddrs(ifaddrs_ptr);

    if (count == 0)
    {
        free(interfaces);
        return NULL;
    }

    return interfaces;
}

static int validate_config_values(const char *prog_path)
{
    if (!prog_path || strlen(prog_path) == 0)
    {
        fprintf(stderr, "Error: Program path is missing or empty\n");
        return -1;
    }

    if (access(prog_path, R_OK) != 0)
    {
        fprintf(stderr, "Error: Cannot read program file: %s\n", prog_path);
        return -1;
    }

    return 0;
}

static int load_and_find_program(const char *prog_path, const char *section_name)
{
    global_obj = bpf_object__open(prog_path);
    if (!global_obj)
    {
        fprintf(stderr, "Failed to open program from %s\n", prog_path);
        return -1;
    }

    if (bpf_object__load(global_obj) < 0)
    {
        fprintf(stderr, "Failed to load program\n");
        bpf_object__close(global_obj);
        return -1;
    }

    // Try to find program by section name from config first
    if (section_name && *section_name)
    {
        global_prog = bpf_object__find_program_by_name(global_obj, section_name);
    }
    
    // Fall back to default names if section name not found
    if (!global_prog)
        global_prog = bpf_object__find_program_by_name(global_obj, "rp_router");
    if (!global_prog)
        global_prog = bpf_object__find_program_by_name(global_obj, "rpa_router");
    
    if (!global_prog)
    {
        fprintf(stderr, "Failed to find program entry point\n");
        bpf_object__close(global_obj);
        return -1;
    }

    return 0;
}

static int load_xdp_program(const char *prog_path, const char *section_name, char **interfaces)
{
    if (load_and_find_program(prog_path, section_name) < 0)
        return -1;

    int prog_fd = bpf_program__fd(global_prog);
    if (prog_fd < 0)
    {
        fprintf(stderr, "Failed to get XDP program file descriptor\n");
        return -1;
    }

    int attached_count = 0;
    for (int i = 0; interfaces[i] != NULL; i++)
    {
        int ifindex = if_nametoindex(interfaces[i]);
        if (ifindex == 0)
        {
            printf("Skipping interface %s (not found)\n", interfaces[i]);
            continue;
        }

        int attached = 0;
        const char *mode_name = NULL;
        
        // Try hardware offload first
        if (bpf_xdp_attach(ifindex, prog_fd, XDP_FLAGS_HW_MODE | XDP_FLAGS_UPDATE_IF_NOEXIST, NULL) == 0)
        {
            attached = 1;
            mode_name = "hardware";
        }
        // Try native mode
        else if (bpf_xdp_attach(ifindex, prog_fd, XDP_FLAGS_DRV_MODE | XDP_FLAGS_UPDATE_IF_NOEXIST, NULL) == 0)
        {
            attached = 1;
            mode_name = "native";
        }
        // Fall back to generic mode
        else if (bpf_xdp_attach(ifindex, prog_fd, XDP_FLAGS_SKB_MODE | XDP_FLAGS_UPDATE_IF_NOEXIST, NULL) == 0)
        {
            attached = 1;
            mode_name = "generic";
        }
        
        if (!attached)
        {
            printf("Failed to attach XDP program to interface %s in any mode\n", interfaces[i]);
            continue;
        }

        printf("XDP program attached to interface %s in %s mode\n", interfaces[i], mode_name);
        attached_count++;
    }

    if (attached_count == 0)
    {
        fprintf(stderr, "Failed to attach XDP program to any interface\n");
        return -1;
    }

    printf("XDP program attached to %d interface(s)\n", attached_count);
    return 0;
}

static int load_tc_program(const char *prog_path, const char *section_name, char **interfaces)
{
    if (load_and_find_program(prog_path, section_name) < 0)
        return -1;

    int prog_fd = bpf_program__fd(global_prog);
    if (prog_fd < 0)
    {
        fprintf(stderr, "Failed to get TC program file descriptor\n");
        return -1;
    }

    int attached_count = 0;
    for (int i = 0; interfaces[i] != NULL; i++)
    {
        int ifindex = if_nametoindex(interfaces[i]);
        if (ifindex == 0)
        {
            printf("Skipping interface %s (not found)\n", interfaces[i]);
            continue;
        }

        // Create TC clsact qdisc and attach to ingress
        LIBBPF_OPTS(bpf_tc_hook, hook, .ifindex = ifindex, .attach_point = BPF_TC_INGRESS);
        LIBBPF_OPTS(bpf_tc_opts, opts, .handle = 1, .priority = 1, .prog_fd = prog_fd);

        // Create clsact qdisc (ignore if exists)
        int ret = bpf_tc_hook_create(&hook);
        if (ret && ret != -EEXIST)
        {
            printf("Failed to create TC clsact qdisc on interface %s: %s\n", interfaces[i], strerror(-ret));
            continue;
        }

        // Attach TC program to ingress
        ret = bpf_tc_attach(&hook, &opts);
        if (ret)
        {
            printf("Failed to attach TC program to interface %s ingress: %s\n", interfaces[i], strerror(-ret));
            continue;
        }

        printf("TC program attached to interface %s ingress\n", interfaces[i]);
        attached_count++;
    }

    if (attached_count == 0)
    {
        fprintf(stderr, "Failed to attach TC program to any interface\n");
        return -1;
    }

    printf("TC program attached to %d interface(s) ingress\n", attached_count);
    return 0;
}

int main(int argc, char *argv[])
{
    if (argc < 2)
    {
        fprintf(stderr, "Usage: %s <config_file>\n", argv[0]);
        return 1;
    }

    const char *config_file = argv[1];
    char *program_type = get_value_from_config(config_file, "PROGRAM_TYPE");
    char *prog_path = get_value_from_config(config_file, "PROG_PATH");
    char *section = get_value_from_config(config_file, "SECTION");

    if (validate_config_values(prog_path) < 0)
        return 1;

    printf("Configuration loaded:\n");
    printf("  Program Type: %s\n", program_type ? program_type : "TC (default)");
    printf("  Program Path: %s\n", prog_path);

    int is_xdp = (program_type && strcmp(program_type, "XDP") == 0);
    int result = 0;

    if (is_xdp)
    {
        printf("Loading XDP to all available interfaces\n");

        char **interfaces = get_all_interfaces();
        if (!interfaces || !interfaces[0])
        {
            fprintf(stderr, "No active network interfaces found\n");
            result = -1;
        }
        else
        {
            printf("Found interfaces: ");
            for (int i = 0; interfaces[i] != NULL; i++)
                printf("%s%s", interfaces[i], interfaces[i + 1] ? ", " : "");
            printf("\n");

            result = load_xdp_program(prog_path, section, interfaces);

            for (int i = 0; interfaces[i] != NULL; i++)
                free(interfaces[i]);
            free(interfaces);
        }
    }
    else
    {
        printf("Loading TC program and attaching to all interfaces ingress\n");
        
        char **interfaces = get_all_interfaces();
        if (!interfaces || !interfaces[0])
        {
            fprintf(stderr, "No active network interfaces found\n");
            result = -1;
        }
        else
        {
            printf("Found interfaces: ");
            for (int i = 0; interfaces[i] != NULL; i++)
                printf("%s%s", interfaces[i], interfaces[i + 1] ? ", " : "");
            printf("\n");

            result = load_tc_program(prog_path, section, interfaces);

            for (int i = 0; interfaces[i] != NULL; i++)
                free(interfaces[i]);
            free(interfaces);
        }
    }

    if (prog_path) free(prog_path);
    if (section) free(section);
    if (program_type) free(program_type);

    if (result < 0)
        cleanup_and_exit(1);

    printf("Program loaded successfully.\n");
    cleanup_and_exit(0);
}