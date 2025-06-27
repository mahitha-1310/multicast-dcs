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
#include "../common/util.h"


static struct bpf_object *global_obj = NULL;
static struct bpf_program *global_prog = NULL;

static void cleanup_and_exit(int code)
{
    if (global_obj)
        bpf_object__close(global_obj);


    exit(code);
}



static int validate_config_values(const char *tc_prog_path, const char *tc_section)
{
    if (!tc_prog_path || strlen(tc_prog_path) == 0)
    {
        fprintf(stderr, "Error: TC_PROG_PATH is missing or empty\n");
        return -1;
    }

    if (!tc_section || strlen(tc_section) == 0)
    {
        fprintf(stderr, "Error: TC_SECTION is missing or empty\n");
        return -1;
    }

    if (access(tc_prog_path, R_OK) != 0)
    {
        fprintf(stderr, "Error: Cannot read TC program file: %s\n", tc_prog_path);
        perror("access");
        return -1;
    }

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
    char *tc_prog_path = get_value_from_config(config_file, "TC_PROG_PATH");
    char *tc_section = get_value_from_config(config_file, "TC_SECTION");

    if (validate_config_values(tc_prog_path, tc_section) < 0)
        return 1;


    printf("Configuration loaded:\n");
    printf("  TC Program: %s\n", tc_prog_path);
    printf("  TC Section: %s\n", tc_section);
    printf("\n");

    global_obj = bpf_object__open(tc_prog_path);
    if (!global_obj)
    {
        fprintf(stderr, "Failed to open TC program from %s\n", tc_prog_path);
        perror("bpf_object__open");
        return 1;
    }

    if (bpf_object__load(global_obj) < 0)
    {
        fprintf(stderr, "Failed to load TC program\n");
        bpf_object__close(global_obj);
        return 1;
    }

    global_prog = bpf_object__find_program_by_name(global_obj, "rp_router");
    if (!global_prog)
    {
        fprintf(stderr, "Failed to find TC program section: %s\n", tc_section);
        bpf_object__close(global_obj);
        return 1;
    }

    printf("TC program loaded successfully.\n");

    printf("TC program loaded successfully.\n");
    
    cleanup_and_exit(0);
}
