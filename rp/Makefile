SRC_DIR = src
COMMON_DIR = $(SRC_DIR)/common # needed later
XDP_DIR = $(SRC_DIR)/xdp
USER_DIR = $(SRC_DIR)/user
BUILD_DIR = build
LOADER_DIR = loader

CC = clang
BPF_CFLAGS = -O2 -target bpf -g
CFLAGS = -Wall -Wextra -O2
LDFLAGS = -lelf -lbpf

XDP_PROG = $(BUILD_DIR)/xdp.o
UPLOAD_TABLE = $(LOADER_DIR)/upload_table
LOADER = $(LOADER_DIR)/loader

all: $(UPLOAD_TABLE) $(LOADER) $(XDP_PROG)

$(XDP_PROG): $(XDP_DIR)/xdp.c | $(BUILD_DIR)
	$(CC) $(BPF_CFLAGS) -c $< -o $@

$(UPLOAD_TABLE): $(USER_DIR)/upload_table.c | $(LOADER_DIR)
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

$(LOADER): $(USER_DIR)/loader.c | $(LOADER_DIR)
	$(CC) $(CFLAGS) $< -o $@ $(LDFLAGS)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(LOADER_DIR):
	mkdir -p $(LOADER_DIR)

upload_table: $(UPLOAD_TABLE)
loader: $(LOADER)
xdp: $(XDP_PROG)

clean:
	rm -rf $(BUILD_DIR) $(LOADER_DIR)/upload_table $(LOADER_DIR)/loader
