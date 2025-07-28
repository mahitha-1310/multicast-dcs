#ifndef INTERFACE_MCDS_H
#define INTERFACE_MCDS_H
#include "./types.h"

typedef struct
{
  MCDS_T state;
  uint32_t data_length;
  unsigned char data[];
} mcds_i;

#endif