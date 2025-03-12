#include <linux/bpf.h>
#include <bpf/bpf_helpers.h>

#define MAX_IFACES 15

struct
{
  __uint(type, BPF_MAP_TYPE_DEVMAP);
  __uint(key_size, sizeof(__u32));
  __uint(value_size, sizeof(__u32));
  __uint(max_entries, MAX_IFACES);
} forward_ifaces SEC(".maps");

SEC("xdp_router")
int rp_router(struct xdp_md *ctx)
{
  return bpf_redirect_map(&forward_ifaces, ctx->ingress_ifindex, XDP_PASS);
}

char _license[] SEC("license") = "GPL";
