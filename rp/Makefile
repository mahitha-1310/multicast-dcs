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
LIBBPF_INSTALL_DIR = /usr/lib64
LIBBPF_HEADERS = /usr/include

CC = clang
BPF_CFLAGS = -O2 -target bpf -g -Wall -Wextra
CFLAGS = -Wall -Wextra -O2 -g -I$(COMMON_DIR) -I$(INTERFACE_DIR) -I$(LIBBPF_HEADERS)
LDFLAGS = -L$(LIBBPF_INSTALL_DIR) -lelf -lbpf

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
TEST_XDP_RP = $(BUILD_DIR)/test_xdp_rp.o
TEST_TC_RP = $(BUILD_DIR)/test_tc_rp.o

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
TEST_XDP_RP_SOURCES = $(TEST_DIR)/test_xdp_rp.c
TEST_TC_RP_SOURCES = $(TEST_DIR)/test_tc_rp.c
COMMON_HEADERS = $(wildcard $(COMMON_DIR)/*.h) $(wildcard $(INTERFACE_DIR)/*.h)

.DEFAULT_GOAL := userspace

# Userspace only components (complete versions + peer)
userspace: $(PEER) $(RP_COMPLETE) $(RPA_COMPLETE)

# XDP build: XDP programs + userspace daemons + peer
xdp: dependencies $(XDP_PROG) $(XDP_RPA_PROG) $(LOADER) $(PEER) $(RP) $(RPA)

# TC build: TC programs + userspace daemons + peer  
tc: dependencies $(TC_PROG) $(TC_RPA_PROG) $(LOADER) $(PEER) $(RP) $(RPA)

# Build everything
all: dependencies $(TC_PROG) $(TC_RPA_PROG) $(XDP_PROG) $(XDP_RPA_PROG) $(LOADER) $(PEER) $(RP) $(RPA) $(RP_COMPLETE) $(RPA_COMPLETE)

.PHONY: dependencies
dependencies: install_libbpf

.PHONY: install_libbpf
install_libbpf:
	@echo "Checking libbpf installation..."
	@if [ ! -f "$(LIBBPF_HEADERS)/bpf/libbpf.h" ] || [ ! -f "$(LIBBPF_INSTALL_DIR)/libbpf.so" ]; then \
		echo "Installing libbpf..."; \
		rm -rf libbpf; \
		git clone --depth=1 --branch v1.5.0 https://github.com/libbpf/libbpf.git; \
		cd libbpf/src && make && sudo make install DESTDIR=/ PREFIX=/usr; \
		sudo ldconfig; \
		echo "libbpf installed successfully."; \
	else \
		echo "libbpf already installed."; \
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

$(TEST_XDP_RP): $(TEST_XDP_RP_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR)
	@echo "Building test XDP program: $@"
	$(CC) $(BPF_CFLAGS) -I$(COMMON_DIR) -I$(INTERFACE_DIR) -c $(TEST_XDP_RP_SOURCES) -o $@

$(TEST_TC_RP): $(TEST_TC_RP_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR)
	@echo "Building test TC program: $@"
	$(CC) $(BPF_CFLAGS) -I$(COMMON_DIR) -I$(INTERFACE_DIR) -c $(TEST_TC_RP_SOURCES) -o $@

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
test: $(TEST_PEER) $(TEST_XDP_RP) $(TEST_TC_RP)
	@echo "Test programs built successfully in $(BUILD_DIR)/"
	@echo "  $(TEST_PEER) - Userspace test"
	@echo "  $(TEST_XDP_RP) - XDP BPF test program"
	@echo "  $(TEST_TC_RP) - TC BPF test program"

.PHONY: install
install: all
	@echo "Installing binaries..."
	sudo install -m 755 $(LOADER) /usr/local/bin/
	sudo install -m 755 $(PEER) /usr/local/bin/
	sudo install -m 755 $(RP) /usr/local/bin/
	sudo install -m 755 $(RPA) /usr/local/bin/
	sudo install -m 755 $(RP_COMPLETE) /usr/local/bin/
	sudo install -m 755 $(RPA_COMPLETE) /usr/local/bin/
	sudo install -m 644 $(TC_PROG) /usr/local/share/
	sudo install -m 644 $(TC_RPA_PROG) /usr/local/share/
	sudo install -m 644 $(XDP_PROG) /usr/local/share/
	sudo install -m 644 $(XDP_RPA_PROG) /usr/local/share/
	@echo "Installation complete."

.PHONY: uninstall
uninstall:
	@echo "Uninstalling binaries..."
	sudo rm -f /usr/local/bin/loader /usr/local/bin/peer /usr/local/bin/rp /usr/local/bin/rpa /usr/local/bin/rp_complete /usr/local/bin/rpa_complete
	sudo rm -f /usr/local/share/tc_rp.o /usr/local/share/tc_rpa.o /usr/local/share/xdp_rp.o /usr/local/share/xdp_rpa.o
	@echo "Uninstall complete."

.PHONY: clean
clean:
	@echo "Cleaning build artifacts..."
	rm -rf $(BUILD_DIR)

.PHONY: distclean
distclean: clean
	@echo "Cleaning all generated files..."
	rm -rf libbpf

.PHONY: clean-deps
clean-deps:
	@echo "Cleaning dependency source directories..."
	rm -rf libbpf

.PHONY: help
help:
	@echo "Available targets:"
	@echo "  userspace    - Build userspace-only components (us_peer, us_rp_complete, us_rpa_complete) [default]"
	@echo "  xdp          - Build XDP components (xdp_rp.o, xdp_rpa.o, loader, us_peer, us_rp, us_rpa)"
	@echo "  tc           - Build TC components (tc_rp.o, tc_rpa.o, loader, us_peer, us_rp, us_rpa)"
	@echo "  all          - Build all components"
	@echo "  test         - Build test programs in src/test"
	@echo "  dependencies - Install libbpf"
	@echo "  debug        - Build with debug flags"
	@echo "  check        - Check build environment"
	@echo "  install      - Install binaries to system"
	@echo "  uninstall    - Remove installed binaries"
	@echo "  clean        - Remove build artifacts"
	@echo "  distclean    - Remove all generated files"
	@echo "  help         - Show this help message"

# Prevent make from deleting intermediate files
.PRECIOUS: $(BUILD_DIR)/%.o

# Include dependency files if they exist
-include $(BUILD_DIR)/*.d