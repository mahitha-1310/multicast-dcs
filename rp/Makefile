SRC_DIR = src
COMMON_DIR = $(SRC_DIR)/common
INTERFACE_DIR = $(SRC_DIR)/interface
TC_DIR = $(SRC_DIR)/tc
XDP_DIR = $(SRC_DIR)/xdp
HXDP_DIR = $(SRC_DIR)/hxdp
USER_DIR = $(SRC_DIR)/user
TEST_DIR = $(SRC_DIR)/test
BUILD_DIR = build
LOADER_DIR = loader

LIBBPF_DIR = libbpf/src
LIBBPF_INSTALL_DIR = $(LIBBPF_DIR)
LIBBPF_HEADERS = $(LIBBPF_DIR)/../include
LIBBPF_UAPI = $(LIBBPF_DIR)/../include/uapi

CC = clang

# Optional: specify kernel include path for systems with older headers
# Usage: make hxdp KERNEL_INCLUDE=/path/to/linux-x.x.x/include
ifdef KERNEL_INCLUDE
KERNEL_INCLUDE_FLAGS = -I$(KERNEL_INCLUDE)
HXDP_INCLUDE_FLAGS = -I$(LIBBPF_HEADERS) -I$(KERNEL_INCLUDE)/uapi -I$(KERNEL_INCLUDE)
else
HXDP_INCLUDE_FLAGS = -I$(LIBBPF_HEADERS)
endif

BPF_CFLAGS = -O2 -target bpf -g -Wall -Wextra $(KERNEL_INCLUDE_FLAGS) -I$(LIBBPF_HEADERS) -D__wsum=__u32
HXDP_BPF_CFLAGS = -O2 -target bpf -g -Wall -Wextra $(HXDP_INCLUDE_FLAGS) -D__wsum=__u32
CFLAGS = -Wall -Wextra -O2 -g -I$(LIBBPF_UAPI) -I$(LIBBPF_HEADERS) -I$(COMMON_DIR) -I$(INTERFACE_DIR)
LDFLAGS = $(LIBBPF_INSTALL_DIR)/libbpf.a -lelf -lz

TC_PROG = $(BUILD_DIR)/tc_rp.o
TC_RPA_PROG = $(BUILD_DIR)/tc_rpa.o
XDP_PROG = $(BUILD_DIR)/xdp_rp.o
XDP_RPA_PROG = $(BUILD_DIR)/xdp_rpa.o
HXDP_RP_PROG = $(BUILD_DIR)/hxdp_rp.o
HXDP_RPA_PROG = $(BUILD_DIR)/hxdp_rpa.o
PEER = $(BUILD_DIR)/peer
LOADER = $(BUILD_DIR)/loader
RP = $(BUILD_DIR)/rp
RPA = $(BUILD_DIR)/rpa
RP_COMPLETE = $(BUILD_DIR)/rp_complete
RPA_COMPLETE = $(BUILD_DIR)/rpa_complete
TEST_PEER_SEQ = $(BUILD_DIR)/test_peer_seq
TEST_RP_SEQ = $(BUILD_DIR)/test_rp_seq
TEST_XDP_RP_SEQ = $(BUILD_DIR)/test_xdp_rp_seq.o
TEST_TC_RP_SEQ = $(BUILD_DIR)/test_tc_rp_seq.o
TEST_HXDP_RP_SEQ = $(BUILD_DIR)/test_hxdp_rp_seq.o

TC_SOURCES = $(TC_DIR)/tc_rp.c
TC_RPA_SOURCES = $(TC_DIR)/tc_rpa.c
XDP_SOURCES = $(XDP_DIR)/xdp_rp.c
XDP_RPA_SOURCES = $(XDP_DIR)/xdp_rpa.c
HXDP_RP_SOURCES = $(HXDP_DIR)/hxdp_rp.c
HXDP_RPA_SOURCES = $(HXDP_DIR)/hxdp_rpa.c
LOADER_SOURCES = $(USER_DIR)/loader.c
PEER_SOURCES = $(USER_DIR)/us_peer.c
RP_SOURCES = $(USER_DIR)/us_rp.c
RPA_SOURCES = $(USER_DIR)/us_rpa.c
RP_COMPLETE_SOURCES = $(USER_DIR)/us_rp_complete.c
RPA_COMPLETE_SOURCES = $(USER_DIR)/us_rpa_complete.c
TEST_PEER_SEQ_SOURCES = $(TEST_DIR)/test_peer_seq.c
TEST_RP_SEQ_SOURCES = $(TEST_DIR)/test_rp_seq.c
TEST_XDP_RP_SEQ_SOURCES = $(TEST_DIR)/test_xdp_rp_seq.c
TEST_TC_RP_SEQ_SOURCES = $(TEST_DIR)/test_tc_rp_seq.c
TEST_HXDP_RP_SEQ_SOURCES = $(TEST_DIR)/hxdp/test_hxdp_rp_seq.c
COMMON_HEADERS = $(wildcard $(COMMON_DIR)/*.h) $(wildcard $(INTERFACE_DIR)/*.h) $(wildcard $(TEST_DIR)/include/*.h)

.DEFAULT_GOAL := userspace

.PHONY: print-compiler-info
print-compiler-info:
	@echo "========================================="
	@echo "Compiler: $(CC)"
	@$(CC) --version | head -n1
	@echo "========================================="

userspace: print-compiler-info dependencies $(PEER) $(RP_COMPLETE) $(RPA_COMPLETE)

xdp: print-compiler-info dependencies $(XDP_PROG) $(XDP_RPA_PROG) $(LOADER) $(PEER) $(RP) $(RPA)

hxdp: print-compiler-info dependencies $(HXDP_RP_PROG) $(HXDP_RPA_PROG) $(LOADER) $(PEER)

tc: print-compiler-info dependencies $(TC_PROG) $(TC_RPA_PROG) $(LOADER) $(PEER) $(RP) $(RPA)

all: print-compiler-info dependencies $(TC_PROG) $(TC_RPA_PROG) $(XDP_PROG) $(XDP_RPA_PROG) $(LOADER) $(PEER) $(RP) $(RPA) $(RP_COMPLETE) $(RPA_COMPLETE)

.PHONY: dependencies
dependencies: install_libbpf

.PHONY: install_libbpf
install_libbpf:
	@echo "Building project libbpf..."
	@if [ ! -f "$(LIBBPF_INSTALL_DIR)/libbpf.a" ]; then \
		echo "Installing libbpf..."; \
		rm -rf libbpf; \
		git clone --depth=1 --branch v1.3.0 https://github.com/libbpf/libbpf.git; \
		rm -rf libbpf/.git; \
		cd libbpf/src && make && make install_headers PREFIX=../; \
		echo "libbpf built successfully."; \
	else \
		echo "libbpf already built."; \
	fi


$(BUILD_DIR):
	@mkdir -p $@

$(TC_PROG): $(TC_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR)
	@echo "Building TC program: $@"
	$(CC) $(BPF_CFLAGS) -I$(COMMON_DIR) -I$(INTERFACE_DIR) -c $(TC_SOURCES) -o $@

$(TC_RPA_PROG): $(TC_RPA_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR)
	@echo "Building TC RPA program: $@"
	$(CC) $(BPF_CFLAGS) -I$(COMMON_DIR) -I$(INTERFACE_DIR) -c $(TC_RPA_SOURCES) -o $@

$(XDP_PROG): $(XDP_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR)
	@echo "Building XDP program: $@"
	$(CC) $(BPF_CFLAGS) -I$(COMMON_DIR) -I$(INTERFACE_DIR) -c $(XDP_SOURCES) -o $@

$(XDP_RPA_PROG): $(XDP_RPA_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR)
	@echo "Building XDP RPA program: $@"
	$(CC) $(BPF_CFLAGS) -I$(COMMON_DIR) -I$(INTERFACE_DIR) -c $(XDP_RPA_SOURCES) -o $@

$(HXDP_RP_PROG): $(HXDP_RP_SOURCES) | $(BUILD_DIR)
	@echo "Building hXDP RP program (using system headers): $@"
	$(CC) $(HXDP_BPF_CFLAGS) -c $(HXDP_RP_SOURCES) -o $@

$(HXDP_RPA_PROG): $(HXDP_RPA_SOURCES) | $(BUILD_DIR)
	@echo "Building hXDP RPA program (using system headers): $@"
	$(CC) $(HXDP_BPF_CFLAGS) -c $(HXDP_RPA_SOURCES) -o $@

$(LOADER): $(LOADER_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR) dependencies
	@echo "Building loader: $@"
	$(CC) $(CFLAGS) $(LOADER_SOURCES) -o $@ $(LDFLAGS)

$(PEER): $(PEER_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR) dependencies
	@echo "Building peer: $@"
	$(CC) $(CFLAGS) $(PEER_SOURCES) -o $@ $(LDFLAGS)

$(RP): $(RP_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR) dependencies
	@echo "Building rp: $@"
	$(CC) $(CFLAGS) -pthread $(RP_SOURCES) -o $@ $(LDFLAGS)

$(RPA): $(RPA_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR) dependencies
	@echo "Building rpa: $@"
	$(CC) $(CFLAGS) -pthread $(RPA_SOURCES) -o $@ $(LDFLAGS)

$(RP_COMPLETE): $(RP_COMPLETE_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR) dependencies
	@echo "Building rp_complete: $@"
	$(CC) $(CFLAGS) -pthread $(RP_COMPLETE_SOURCES) -o $@ $(LDFLAGS)

$(RPA_COMPLETE): $(RPA_COMPLETE_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR) dependencies
	@echo "Building rpa_complete: $@"
	$(CC) $(CFLAGS) -pthread $(RPA_COMPLETE_SOURCES) -o $@ $(LDFLAGS)


$(TEST_PEER_SEQ): $(TEST_PEER_SEQ_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR) dependencies
	@echo "Building test_peer_seq: $@"
	$(CC) $(CFLAGS) -I$(TEST_DIR)/include $(TEST_PEER_SEQ_SOURCES) -o $@ $(LDFLAGS) -lm -pthread

$(TEST_RP_SEQ): $(TEST_RP_SEQ_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR) dependencies
	@echo "Building test_rp_seq: $@"
	$(CC) $(CFLAGS) -I$(TEST_DIR)/include $(TEST_RP_SEQ_SOURCES) -o $@ $(LDFLAGS) -lm -pthread

$(TEST_XDP_RP_SEQ): $(TEST_XDP_RP_SEQ_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR)
	@echo "Building test XDP sequence program: $@"
	$(CC) $(BPF_CFLAGS) -I$(COMMON_DIR) -I$(INTERFACE_DIR) -I$(TEST_DIR) -c $(TEST_XDP_RP_SEQ_SOURCES) -o $@

$(TEST_TC_RP_SEQ): $(TEST_TC_RP_SEQ_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR)
	@echo "Building test TC sequence program: $@"
	$(CC) $(BPF_CFLAGS) -I$(COMMON_DIR) -I$(INTERFACE_DIR) -I$(TEST_DIR) -c $(TEST_TC_RP_SEQ_SOURCES) -o $@

$(TEST_HXDP_RP_SEQ): $(TEST_HXDP_RP_SEQ_SOURCES) | $(BUILD_DIR)
	@echo "Building test hXDP sequence program (using system headers): $@"
	$(CC) $(HXDP_BPF_CFLAGS) -c $(TEST_HXDP_RP_SEQ_SOURCES) -o $@

.PHONY: userspace tc xdp hxdp all test loader peer rp rpa rp_complete rpa_complete tc_prog tc_rpa_prog xdp_prog xdp_rpa_prog hxdp_rp_prog hxdp_rpa_prog
loader: $(LOADER)
tc_prog: $(TC_PROG)
tc_rpa_prog: $(TC_RPA_PROG)
xdp_prog: $(XDP_PROG)
xdp_rpa_prog: $(XDP_RPA_PROG)
hxdp_rp_prog: $(HXDP_RP_PROG)
hxdp_rpa_prog: $(HXDP_RPA_PROG)
peer: $(PEER)
rp: $(RP)
rpa: $(RPA)
rp_complete: $(RP_COMPLETE)
rpa_complete: $(RPA_COMPLETE)


.PHONY: debug
debug: CFLAGS += -DDEBUG -g3
debug: BPF_CFLAGS += -DDEBUG
debug: all

.PHONY: check
check:
	@echo "Checking build environment..."
	@which $(CC) >/dev/null || (echo "Error: $(CC) not found" && exit 1)
	@echo "Compiler: $$($(CC) --version | head -n1)"
	@echo "Build directories: $(BUILD_DIR)"
	@echo "Source files found:"
	@find $(SRC_DIR) -name "*.c" -o -name "*.h" | head -10

.PHONY: test-seq
test-seq: print-compiler-info dependencies $(TEST_PEER_SEQ) $(TEST_RP_SEQ) $(TEST_XDP_RP_SEQ) $(TEST_TC_RP_SEQ) $(LOADER)
	@echo "Sequence test programs built successfully in $(BUILD_DIR)/"
	@echo "  $(TEST_PEER_SEQ) - Performance test client with sequence tracking"
	@echo "  $(TEST_RP_SEQ) - Userspace RP with sequence support"
	@echo "  $(TEST_XDP_RP_SEQ) - XDP BPF RP with sequence support"
	@echo "  $(TEST_TC_RP_SEQ) - TC BPF RP with sequence support"
	@echo "  $(LOADER) - BPF program loader"

.PHONY: hxdp-test-seq
hxdp-test-seq: print-compiler-info dependencies $(TEST_HXDP_RP_SEQ) $(TEST_PEER_SEQ) $(LOADER)
	@echo "hXDP test programs built successfully in $(BUILD_DIR)/"
	@echo "  $(TEST_HXDP_RP_SEQ) - hXDP BPF RP with sequence support (using system headers, hardware-accelerated compatible)"
	@echo "  $(TEST_PEER_SEQ) - Performance test client with sequence tracking"
	@echo "  $(LOADER) - BPF program loader"


.PHONY: clean
clean:
	@echo "Cleaning build artifacts..."
	rm -rf $(BUILD_DIR)

.PHONY: clean-deps
clean-deps:
	@echo "Cleaning dependency source directories..."
	rm -rf libbpf

.PHONY: distclean
distclean: clean clean-deps
	@echo "Full clean completed."

.PHONY: help
help:
	@echo "Available targets:"
	@echo "  userspace      - Build userspace-only components (peer, rp_complete, rpa_complete) [default]"
	@echo "  xdp            - Build XDP components (xdp_rp.o, xdp_rpa.o, loader, peer, rp, rpa)"
	@echo "  tc             - Build TC components (tc_rp.o, tc_rpa.o, loader, peer, rp, rpa)"
	@echo "  hxdp           - Build hXDP production (hxdp_rp.o, hxdp_rpa.o, loader, peer)"
	@echo "  hxdp-test-seq  - Build hXDP test (test_hxdp_rp_seq.o, test_peer_seq, loader)"
	@echo "  all            - Build all non-hXDP components (userspace + xdp + tc)"
	@echo "  test-seq       - Build sequence tracking test programs (XDP, TC, userspace variants)"
	@echo "  dependencies   - Install project libbpf (v1.3.0)"
	@echo "  debug          - Build with debug flags"
	@echo "  check          - Check build environment"
	@echo "  clean          - Remove build artifacts"
	@echo "  distclean      - Remove all generated files including libbpf"
	@echo "  help           - Show this help message"
	@echo ""
	@echo "Build options:"
	@echo "  KERNEL_INCLUDE - Path to kernel headers for older systems (hXDP targets only)"
	@echo "                   Example: make hxdp KERNEL_INCLUDE=/path/to/linux-x.x.x/include"

# Prevent make from deleting intermediate files
.PRECIOUS: $(BUILD_DIR)/%.o

# Include dependency files if they exist
-include $(BUILD_DIR)/*.d