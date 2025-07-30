SRC_DIR = src
COMMON_DIR = $(SRC_DIR)/common
INTERFACE_DIR = $(SRC_DIR)/interface
TC_DIR = $(SRC_DIR)/tc
XDP_DIR = $(SRC_DIR)/xdp
USER_DIR = $(SRC_DIR)/user
TEST_DIR = $(SRC_DIR)/test
BUILD_DIR = build
LOADER_DIR = loader

LIBBPF_DIR = libbpf/src
LIBBPF_INSTALL_DIR = $(LIBBPF_DIR)
LIBBPF_HEADERS = $(LIBBPF_DIR)/../include

CC = clang
BPF_CFLAGS = -O2 -target bpf -g -Wall -Wextra
CFLAGS = -Wall -Wextra -O2 -g -I$(LIBBPF_HEADERS) -I$(COMMON_DIR) -I$(INTERFACE_DIR)
LDFLAGS = $(LIBBPF_INSTALL_DIR)/libbpf.a -lelf -lz

TC_PROG = $(BUILD_DIR)/tc_rp.o
TC_RPA_PROG = $(BUILD_DIR)/tc_rpa.o
XDP_PROG = $(BUILD_DIR)/xdp_rp.o
XDP_RPA_PROG = $(BUILD_DIR)/xdp_rpa.o
PEER = $(BUILD_DIR)/peer
LOADER = $(BUILD_DIR)/loader
RP = $(BUILD_DIR)/rp
RPA = $(BUILD_DIR)/rpa
RP_COMPLETE = $(BUILD_DIR)/rp_complete
RPA_COMPLETE = $(BUILD_DIR)/rpa_complete
TEST_PEER = $(BUILD_DIR)/test_peer
TEST_RP = $(BUILD_DIR)/test_rp
TEST_XDP_RP = $(BUILD_DIR)/test_xdp_rp.o
TEST_TC_RP = $(BUILD_DIR)/test_tc_rp.o
TEST_PEER_SEQ = $(BUILD_DIR)/test_peer_seq
TEST_RP_SEQ = $(BUILD_DIR)/test_rp_seq
TEST_XDP_RP_SEQ = $(BUILD_DIR)/test_xdp_rp_seq.o
TEST_TC_RP_SEQ = $(BUILD_DIR)/test_tc_rp_seq.o

TC_SOURCES = $(TC_DIR)/tc_rp.c
TC_RPA_SOURCES = $(TC_DIR)/tc_rpa.c
XDP_SOURCES = $(XDP_DIR)/xdp_rp.c
XDP_RPA_SOURCES = $(XDP_DIR)/xdp_rpa.c
LOADER_SOURCES = $(USER_DIR)/loader.c
PEER_SOURCES = $(USER_DIR)/us_peer.c
RP_SOURCES = $(USER_DIR)/us_rp.c
RPA_SOURCES = $(USER_DIR)/us_rpa.c
RP_COMPLETE_SOURCES = $(USER_DIR)/us_rp_complete.c
RPA_COMPLETE_SOURCES = $(USER_DIR)/us_rpa_complete.c
TEST_PEER_SOURCES = $(TEST_DIR)/test_peer.c
TEST_RP_SOURCES = $(TEST_DIR)/test_rp.c
TEST_XDP_RP_SOURCES = $(TEST_DIR)/test_xdp_rp.c
TEST_TC_RP_SOURCES = $(TEST_DIR)/test_tc_rp.c
TEST_PEER_SEQ_SOURCES = $(TEST_DIR)/test_peer_seq.c $(TEST_DIR)/test_utils.c
TEST_RP_SEQ_SOURCES = $(TEST_DIR)/test_rp_seq.c $(TEST_DIR)/test_utils.c
TEST_XDP_RP_SEQ_SOURCES = $(TEST_DIR)/test_xdp_rp_seq.c
TEST_TC_RP_SEQ_SOURCES = $(TEST_DIR)/test_tc_rp_seq.c
COMMON_HEADERS = $(wildcard $(COMMON_DIR)/*.h) $(wildcard $(INTERFACE_DIR)/*.h)

.DEFAULT_GOAL := userspace

userspace: $(PEER) $(RP_COMPLETE) $(RPA_COMPLETE)

xdp: dependencies $(XDP_PROG) $(XDP_RPA_PROG) $(LOADER) $(PEER) $(RP) $(RPA)

tc: dependencies $(TC_PROG) $(TC_RPA_PROG) $(LOADER) $(PEER) $(RP) $(RPA)

all: dependencies $(TC_PROG) $(TC_RPA_PROG) $(XDP_PROG) $(XDP_RPA_PROG) $(LOADER) $(PEER) $(RP) $(RPA) $(RP_COMPLETE) $(RPA_COMPLETE)

.PHONY: dependencies
dependencies: install_libbpf

.PHONY: install_libbpf
install_libbpf:
	@echo "Building project libbpf..."
	@if [ ! -f "$(LIBBPF_INSTALL_DIR)/libbpf.a" ]; then \
		echo "Installing libbpf..."; \
		rm -rf libbpf; \
		git clone --depth=1 --branch xdp-multicast https://github.com/abrd97/libbpf.git; \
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

$(TEST_PEER): $(TEST_PEER_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR) dependencies
	@echo "Building test_peer: $@"
	$(CC) $(CFLAGS) $(TEST_PEER_SOURCES) -o $@ $(LDFLAGS) -lm

$(TEST_RP): $(TEST_RP_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR) dependencies
	@echo "Building test_rp: $@"
	$(CC) $(CFLAGS) $(TEST_RP_SOURCES) -o $@ $(LDFLAGS)

$(TEST_XDP_RP): $(TEST_XDP_RP_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR)
	@echo "Building test XDP program: $@"
	$(CC) $(BPF_CFLAGS) -I$(COMMON_DIR) -I$(INTERFACE_DIR) -c $(TEST_XDP_RP_SOURCES) -o $@

$(TEST_TC_RP): $(TEST_TC_RP_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR)
	@echo "Building test TC program: $@"
	$(CC) $(BPF_CFLAGS) -I$(COMMON_DIR) -I$(INTERFACE_DIR) -c $(TEST_TC_RP_SOURCES) -o $@

$(TEST_PEER_SEQ): $(TEST_PEER_SEQ_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR) dependencies
	@echo "Building test_peer_seq: $@"
	$(CC) $(CFLAGS) $(TEST_PEER_SEQ_SOURCES) -o $@ $(LDFLAGS) -lm -pthread

$(TEST_RP_SEQ): $(TEST_RP_SEQ_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR) dependencies
	@echo "Building test_rp_seq: $@"
	$(CC) $(CFLAGS) $(TEST_RP_SEQ_SOURCES) -o $@ $(LDFLAGS) -lm

$(TEST_XDP_RP_SEQ): $(TEST_XDP_RP_SEQ_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR)
	@echo "Building test XDP sequence program: $@"
	$(CC) $(BPF_CFLAGS) -I$(COMMON_DIR) -I$(INTERFACE_DIR) -I$(TEST_DIR) -c $(TEST_XDP_RP_SEQ_SOURCES) -o $@

$(TEST_TC_RP_SEQ): $(TEST_TC_RP_SEQ_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR)
	@echo "Building test TC sequence program: $@"
	$(CC) $(BPF_CFLAGS) -I$(COMMON_DIR) -I$(INTERFACE_DIR) -I$(TEST_DIR) -c $(TEST_TC_RP_SEQ_SOURCES) -o $@

.PHONY: userspace tc xdp all test loader peer rp rpa rp_complete rpa_complete tc_prog tc_rpa_prog xdp_prog xdp_rpa_prog
loader: $(LOADER)
tc_prog: $(TC_PROG)
tc_rpa_prog: $(TC_RPA_PROG)
xdp_prog: $(XDP_PROG)
xdp_rpa_prog: $(XDP_RPA_PROG)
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

.PHONY: test
test: $(TEST_PEER) $(TEST_RP) $(TEST_XDP_RP) $(TEST_TC_RP) $(LOADER)
	@echo "Test programs built successfully in $(BUILD_DIR)/"
	@echo "  $(TEST_PEER) - Performance test client"
	@echo "  $(TEST_RP) - Userspace RP"
	@echo "  $(TEST_XDP_RP) - XDP BPF RP"
	@echo "  $(TEST_TC_RP) - TC BPF RP"
	@echo "  $(LOADER) - BPF program loader"

.PHONY: test-seq
test-seq: $(TEST_PEER_SEQ) $(TEST_RP_SEQ) $(TEST_XDP_RP_SEQ) $(TEST_TC_RP_SEQ) $(LOADER)
	@echo "Sequence test programs built successfully in $(BUILD_DIR)/"
	@echo "  $(TEST_PEER_SEQ) - Performance test client with sequence tracking"
	@echo "  $(TEST_RP_SEQ) - Userspace RP with sequence support"
	@echo "  $(TEST_XDP_RP_SEQ) - XDP BPF RP with sequence support"
	@echo "  $(TEST_TC_RP_SEQ) - TC BPF RP with sequence support"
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
	@echo "  userspace    - Build userspace-only components (us_peer, us_rp_complete, us_rpa_complete) [default]"
	@echo "  xdp          - Build XDP components (xdp_rp.o, xdp_rpa.o, loader, us_peer, us_rp, us_rpa)"
	@echo "  tc           - Build TC components (tc_rp.o, tc_rpa.o, loader, us_peer, us_rp, us_rpa)"
	@echo "  all          - Build all components"
	@echo "  test         - Build test programs in src/test"
	@echo "  test-seq     - Build sequence tracking test programs"
	@echo "  dependencies - Install libbpf"
	@echo "  debug        - Build with debug flags"
	@echo "  check        - Check build environment"
	@echo "  clean        - Remove build artifacts"
	@echo "  distclean    - Remove all generated files"
	@echo "  help         - Show this help message"

# Prevent make from deleting intermediate files
.PRECIOUS: $(BUILD_DIR)/%.o

# Include dependency files if they exist
-include $(BUILD_DIR)/*.d