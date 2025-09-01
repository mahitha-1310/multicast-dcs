#ifndef MCDS_TEST_H
#define MCDS_TEST_H

#include "mdcs.h"
#include <stdint.h>

typedef struct
{
    MCDS_T state;
    uint32_t sequence;
    uint64_t timestamp;
} mcds_test;

#endif