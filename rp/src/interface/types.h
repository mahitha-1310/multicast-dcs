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
  ERROR = 8

} MCDS_T;

// typedef enum
// {
//   ADDR_FAMILY_UNSPEC = 0,
//   ADDR_FAMILY_IPV4 = AF_INET,
//   ADDR_FAMILY_IPV6 = AF_INET6
// } ADDR_FAMILY_T;

// typedef struct
// {
//   ADDR_FAMILY_T family;
//   union
//   {
//     struct in_addr ipv4;
//     struct in6_addr ipv6;
//   } addr;
// } ip_addr_t;

#endif
