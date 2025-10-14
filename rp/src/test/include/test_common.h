#ifndef TEST_COMMON_H
#define TEST_COMMON_H

typedef struct
{
    const char *config_file;
    const char *group_addr;
    int sockfd;
} test_config_t;

#endif