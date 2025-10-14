#ifndef TYPES_H
#define TYPES_H

#ifndef __BPF__
#include <stdint.h>
#include <netinet/in.h>
#endif

typedef enum
{
  JOIN = 0,
  JOIN_ACK = 1,
  JOIN_DENIED = 2,
  LEAVE = 3,
  LEAVE_ACK = 4,
  LEAVE_FAIL = 5,
  KEEP_ALIVE = 6,
  KEEP_ALIVE_ACK = 7,
  MESH_JOIN = 8,
  MESH_JOIN_ACK = 9,
  MESH_JOIN_DENIED = 10,
  MESH_LEAVE = 11,
  MESH_LEAVE_ACK = 12,
  MESH_LEAVE_FAIL = 13,
  MESH_KEEP_ALIVE = 14,
  MESH_KEEP_ALIVE_ACK = 15,
  ERROR = 16
} MCDS_T;

#endif