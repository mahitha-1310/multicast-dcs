#ifndef MCDS_TEST_H
#define MCDS_TEST_H

#include "../../interface/mcds.h"
#include <stdint.h>

// Extended MCDS structure for testing with sequence numbers
typedef struct {
    MCDS_T state;
    uint32_t sequence;
    uint64_t timestamp;  // Optional: for RTT measurements
} mcds_test;

#endif