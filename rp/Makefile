SRC_DIR = src
COMMON_DIR = $(SRC_DIR)/common
INTERFACE_DIR = $(SRC_DIR)/interface
XDP_DIR = $(SRC_DIR)/xdp
USER_DIR = $(SRC_DIR)/user
BUILD_DIR = build
LOADER_DIR = loader

LIBBPF_DIR = libbpf/src
LIBBPF_INSTALL_DIR = /usr/lib64
LIBBPF_HEADERS = /usr/include
XDP_TOOLS_DIR = xdp-tools
XDP_TOOLS_INSTALL_DIR = /usr/local/lib
XDP_TOOLS_HEADERS = /usr/local/include

CC = clang
BPF_CFLAGS = -O2 -target bpf -g -Wall -Wextra
CFLAGS = -Wall -Wextra -O2 -g -I$(COMMON_DIR) -I$(INTERFACE_DIR) -I$(LIBBPF_HEADERS) -I$(XDP_TOOLS_HEADERS)
LDFLAGS = -L$(LIBBPF_INSTALL_DIR) -L$(XDP_TOOLS_INSTALL_DIR) -lelf -lbpf -lxdp

XDP_PROG = $(BUILD_DIR)/xdp_rp.o
PEER = $(BUILD_DIR)/peer
LOADER = $(BUILD_DIR)/loader
RP = $(BUILD_DIR)/rp

XDP_SOURCES = $(XDP_DIR)/xdp_rp.c
LOADER_SOURCES = $(USER_DIR)/loader.c
PEER_SOURCES = $(USER_DIR)/us_peer.c
RP_SOURCES = $(USER_DIR)/us_rp.c
COMMON_HEADERS = $(wildcard $(COMMON_DIR)/*.h) $(wildcard $(INTERFACE_DIR)/*.h)

.DEFAULT_GOAL := all

all: dependencies $(XDP_PROG) $(LOADER) $(PEER) $(RP)

.PHONY: dependencies
dependencies: install_libbpf install_xdp_tool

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

.PHONY: install_xdp_tool
install_xdp_tool: install_libbpf
	@echo "Checking libxdp installation..."
	@if [ ! -f "$(XDP_TOOLS_HEADERS)/xdp/libxdp.h" ] || [ ! -f "$(XDP_TOOLS_INSTALL_DIR)/libxdp.so" ]; then \
		echo "Installing libxdp..."; \
		rm -rf xdp-tools; \
		git clone --depth=1 --branch v1.5.0 https://github.com/xdp-project/xdp-tools.git; \
		cd xdp-tools && ./configure --prefix=/usr/local && make && sudo make install; \
		sudo ldconfig; \
		echo "libxdp installed successfully."; \
	else \
		echo "libxdp already installed."; \
	fi

$(BUILD_DIR):
	@mkdir -p $@

$(XDP_PROG): $(XDP_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR)
	@echo "Building XDP program: $@"
	$(CC) $(BPF_CFLAGS) -I$(COMMON_DIR) -I$(INTERFACE_DIR) -c $(XDP_SOURCES) -o $@

$(LOADER): $(LOADER_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR) dependencies
	@echo "Building loader: $@"
	$(CC) $(CFLAGS) $(LOADER_SOURCES) -o $@ $(LDFLAGS)

$(PEER): $(PEER_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR) dependencies
	@echo "Building peer: $@"
	$(CC) $(CFLAGS) $(PEER_SOURCES) -o $@ $(LDFLAGS)

$(RP): $(RP_SOURCES) $(COMMON_HEADERS) | $(BUILD_DIR) dependencies
	@echo "Building rp: $@"
	$(CC) $(CFLAGS) $(RP_SOURCES) -o $@ $(LDFLAGS)

.PHONY: loader xdp peer rp
loader: $(LOADER)
xdp: $(XDP_PROG)
peer: $(PEER)
rp: $(RP)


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
test: all
	@echo "Running basic tests..."
	@test -f $(XDP_PROG) || (echo "XDP program not built" && exit 1)
	@test -x $(LOADER) || (echo "Loader not built" && exit 1)
	@test -x $(PEER) || (echo "Peer not built" && exit 1)
	@test -x $(RP) || (echo "RP not built" && exit 1)

	@echo "All binaries built successfully!"

.PHONY: install
install: all
	@echo "Installing binaries..."
	sudo install -m 755 $(LOADER) /usr/local/bin/
	sudo install -m 755 $(PEER) /usr/local/bin/
	sudo install -m 755 $(RP) /usr/local/bin/
	sudo install -m 644 $(XDP_PROG) /usr/local/share/
	@echo "Installation complete."

.PHONY: uninstall
uninstall:
	@echo "Uninstalling binaries..."
	sudo rm -f /usr/local/bin/loader /usr/local/bin/peer /usr/local/bin/rp
	sudo rm -f /usr/local/share/xdp_rp.o
	@echo "Uninstall complete."

.PHONY: clean
clean:
	@echo "Cleaning build artifacts..."
	rm -rf $(BUILD_DIR)

.PHONY: distclean
distclean: clean
	@echo "Cleaning all generated files..."
	rm -rf libbpf xdp-tools

.PHONY: clean-deps
clean-deps:
	@echo "Cleaning dependency source directories..."
	rm -rf libbpf xdp-tools

.PHONY: help
help:
	@echo "Available targets:"
	@echo "  all          - Build all components (default)"
	@echo "  dependencies - Install libbpf and libxdp"
	@echo "  xdp          - Build XDP program only"
	@echo "  loader       - Build loader only"
	@echo "  peer         - Build peer only"
	@echo "  rp           - Build rp only"
	@echo "  debug        - Build with debug flags"
	@echo "  test         - Run basic build tests"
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