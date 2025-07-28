#ifndef TYPES_H
#define TYPES_H
#include <stdint.h>
#include <netinet/in.h>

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
  ERROR = 8,
  MESH_JOIN = 9,
  MESH_JOIN_ACK = 10,
  MESH_JOIN_DENIED = 11,
  MESH_LEAVE = 12,
  MESH_LEAVE_ACK = 13,
  MESH_LEAVE_FAIL = 14,
  MESH_KEEP_ALIVE = 15,
  MESH_KEEP_ALIVE_ACK = 16,
  DATA_PLANE = 17
} MCDS_T;

#endif
