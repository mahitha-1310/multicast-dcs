SRC_DIR = src
COMMON_DIR = $(SRC_DIR)/common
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
BPF_CFLAGS = -O2 -target bpf -g
CFLAGS = -Wall -Wextra -O2 -I$(COMMON_DIR) -I$(LIBBPF_HEADERS) -I$(XDP_TOOLS_HEADERS)
LDFLAGS = -lelf -lbpf -lxdp -L$(LIBBPF_INSTALL_DIR) -L$(XDP_TOOLS_INSTALL_DIR)

XDP_PROG = $(BUILD_DIR)/xdp_rp.o
UPLOAD_TABLE = $(LOADER_DIR)/upload_table
LOADER = $(LOADER_DIR)/loader

all: install_libbpf install_xdp_tool $(BUILD_DIR) $(LOADER_DIR) $(UPLOAD_TABLE) $(LOADER) $(XDP_PROG)

.PHONY: install_libbpf
install_libbpf:
	@if [ ! -d "$(LIBBPF_INSTALL_DIR)" ] || [ ! -f "$(LIBBPF_HEADERS)/bpf/libbpf.h" ]; then \
		echo "libbpf not found. Installing..."; \
		rm -rf $(LIBBPF_DIR); \
		git clone --branch v1.5.0 https://github.com/libbpf/libbpf.git $(LIBBPF_DIR); \
		cd $(LIBBPF_DIR) && make && make install DESTDIR=/; \
		echo "libbpf installed."; \
	else \
		echo "libbpf already installed."; \
	fi

.PHONY: install_xdp_tool
install_xdp_tool:
	@if [ ! -d "$(XDP_TOOLS_INSTALL_DIR)" ] || [ ! -f "$(XDP_TOOLS_HEADERS)/xdp/libxdp.h" ]; then \
		echo "libxdp not found. Installing..."; \
		rm -rf $(XDP_TOOLS_DIR); \
		git clone --branch v1.5.0 https://github.com/xdp-project/xdp-tools.git $(XDP_TOOLS_DIR); \
		cd $(XDP_TOOLS_DIR) && ./configure && make && make install DESTDIR=/; \
		echo "libxdp installed."; \
	else \
		echo "libxdp already installed."; \
	fi

$(BUILD_DIR) $(LOADER_DIR):
	mkdir -p $@

$(XDP_PROG): $(XDP_DIR)/xdp_rp.c | $(BUILD_DIR)
	$(CC) $(BPF_CFLAGS) -I$(COMMON_DIR) -c $< -o $@

$(UPLOAD_TABLE): $(USER_DIR)/upload_table.c | $(LOADER_DIR)
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

$(LOADER): $(USER_DIR)/loader.c | $(LOADER_DIR)
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

upload_table: $(UPLOAD_TABLE)
loader: $(LOADER)
xdp: $(XDP_PROG)

clean:
	rm -rf $(BUILD_DIR) $(LOADER_DIR)/upload_table $(LOADER_DIR)/loader
