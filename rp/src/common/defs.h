#ifndef DEFS_H
#define DEFS_H

#include <linux/types.h>
#include <linux/in6.h>

#define MAX_ENTRIES 12000

struct ip_ifindex
{
  struct in6_addr ip;
  __u32 ifindex;
};

#endif