# ivc-sdk

AXIVC SDK provides the Linux user API, examples, UAPI headers, and kernel driver for AxVisor inter-VM shared-memory communication.

## Layout

- `include/axivc/`: public C SDK headers.
- `include/axivc/internal/`: headers shared by the library and driver.
- `include/uapi/`: stable ABI headers shared with other guests and runtimes.
- `src/`: `libaxivc` implementation.
- `examples/`: fixed-configuration sample tools: `axivc-pub`, `axivc-sub`, and `axivc-pingpong`.
- `driver/`: Linux kernel driver that provides `/dev/axivc`.
- `tests/`: ABI/layout checks.
- `docs/`: design and ABI documents.

## Build

```bash
make CROSS=aarch64-linux-musl- all
make check-uapi HOSTCC=cc
```

Build outputs are written to `build/`:

- `build/libaxivc.a`
- `build/libaxivc.so`
- `build/axivc.pc`
- `build/examples/axivc-pub`
- `build/examples/axivc-sub`
- `build/examples/axivc-pingpong`

## Install

```bash
make install PREFIX=/usr/local
```

Applications can then build with:

```bash
gcc app.c $(pkg-config --cflags --libs axivc) -o app
```
