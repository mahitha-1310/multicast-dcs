# Dependencies

## libbpf
### Install libpdf manually

- if you want to install the BPF deps manually, then follow these steps
- Otherwise the installation is specified in the `Makefile`

```sh
git clone --branch v1.5.0 https://github.com/libbpf/libbpf.git
cd libbpf/src
make
sudo make install
```

### Verify installation:

```sh
ls /usr/lib64/libbpf.*
ls /usr/include/bpf
```

## xdp-tools
### Install xdp-tools manually

- if you want to install the xdp-tools deps manually, then follow these steps
- Otherwise the installation is specified in the `Makefile`

```sh
git clone --branch v1.5.0 https://github.com/xdp-project/xdp-tools.git
cd xdp-tools
./configure
make
sudo make install
```

### Verify installation:

```sh
ls /usr/local/lib/libxdp.*
ls /usr/local/include/xdp
```


# Build binaries

- `make`: install `libbpf` lib and headers if not already existing. build loader, upload_table and the XDP for the RP
- `make upload_table`: build upload_table
- `make loader`: build loader
- `amke clean`: clean build artifacts


