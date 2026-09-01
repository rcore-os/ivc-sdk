# Makefile for the AXIVC SDK user library, examples, and ABI checks.

# Basic information
LIB_NAME 		:= axivc

# Architecture and cross-compilation settings
ARCH 			?= arm64
CROSS 			?= aarch64-linux-musl-
CCOMP 			?= $(CROSS)gcc
CXXCOMP 		?= $(CROSS)g++
CAR 			?= $(CROSS)ar
KERNEL_CROSS_COMPILE ?= aarch64-linux-gnu-
KDIR 			?=

# Input, output, and kernel dependency directories
MAKEFILE_DIR 	:= $(dir $(abspath $(lastword $(MAKEFILE_LIST))))

BUILD_DIR 		?= $(MAKEFILE_DIR)build
DIST_DIR 		?= $(MAKEFILE_DIR)dist
STAGE_DIR 		?= $(DIST_DIR)/rootfs
INCLUDE_DIR 	:= $(MAKEFILE_DIR)include
PREFIX 			?= /usr/local
LIBDIR 			?= $(PREFIX)/lib
INCLUDEDIR 		?= $(PREFIX)/include
PKGCONFIGDIR 	?= $(LIBDIR)/pkgconfig
INSTALL 		?= install

SRC_DIR 		:= $(MAKEFILE_DIR)src
EXAMPLE_SRC_DIR := $(MAKEFILE_DIR)examples
TEST_SRC_DIR 	:= $(MAKEFILE_DIR)tests
DRIVER_DIR 		:= $(MAKEFILE_DIR)driver
ZEPHYR_SAMPLE 	?= all
ZEPHYR_BOARD 	?= qemu_cortex_a53
ZEPHYR_BUILD_ROOT ?= $(BUILD_DIR)/zephyr
ORANGEPI_ZEPHYR_BOARD ?= orangepi_5_plus_rk3588
ORANGEPI_ZEPHYR_BUILD_ROOT ?= $(BUILD_DIR)/zephyr-orangepi
STAGE_DRIVER 	?= 1
STAGE_ZEPHYR_SAMPLES ?= publisher subscriber pingpong zephyr-starry zephyr-starry-benchmark
STARRY_CONFIG 	?= os/StarryOS/configs/board/orangepi-5-plus.toml
STARRY_IMAGE_OUT ?= $(STAGE_DIR)/guest/starry/orangepi-5-plus
STARRY_LOG 	?=
AXIVC_BENCH_ITERATIONS ?=

# Source files and outputs
LIB_SRC 		:= $(wildcard $(SRC_DIR)/*.c)
LIB_OBJ 		:= $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/src/%.o,$(LIB_SRC))
LIB_STATIC		:= $(BUILD_DIR)/lib$(LIB_NAME).a
LIB_SHARED		:= $(BUILD_DIR)/lib$(LIB_NAME).so
PKG_CONFIG_FILE := $(BUILD_DIR)/$(LIB_NAME).pc

EXAMPLE_BIN 	:= $(BUILD_DIR)/examples/axivc-pub \
				   $(BUILD_DIR)/examples/axivc-sub \
				   $(BUILD_DIR)/examples/axivc-pingpong \
				   $(BUILD_DIR)/examples/ivc-demo \
				   $(BUILD_DIR)/examples/ivc-starry-bench

LAYOUT_TEST_SRC := $(TEST_SRC_DIR)/axivc_region_layout_test.c
LAYOUT_TEST_BIN := $(BUILD_DIR)/tests/axivc_region_layout_test
ZEPHYR_STUB_DIR := $(TEST_SRC_DIR)/zephyr_host_stubs
ZEPHYR_CFLAGS 	:= -I$(ZEPHYR_STUB_DIR) -I$(MAKEFILE_DIR)zephyr/include \
				   -I$(INCLUDE_DIR) -Wall -Wextra -std=c11 \
				   -DCONFIG_AXIVC_FALLBACK_POLL_MS=1 \
				   -DCONFIG_AXIVC_MAX_CHANNELS=4
ZEPHYR_CXXFLAGS := -I$(ZEPHYR_STUB_DIR) -I$(MAKEFILE_DIR)zephyr/include \
				   -I$(INCLUDE_DIR) -Wall -Wextra -std=c++17 \
				   -DCONFIG_AXIVC_FALLBACK_POLL_MS=1 \
				   -DCONFIG_AXIVC_MAX_CHANNELS=4


# Compiler flags
CFLAGS 			?= -I$(INCLUDE_DIR)
LIB_CFLAGS 		?= $(CFLAGS) -Wall -Wextra -Os -s -Wl,--gc-sections -fPIC
EXAMPLE_CFLAGS 	?= $(CFLAGS) -Wall -Wextra -Os -s -Wl,--gc-sections -static
EXAMPLE_CXXFLAGS ?= $(CFLAGS) -Wall -Wextra -Os -s -Wl,--gc-sections -static \
				   -fno-exceptions -fno-rtti
STARRY_EXAMPLE_CFLAGS ?= $(EXAMPLE_CFLAGS) -no-pie
STARRY_EXAMPLE_CXXFLAGS ?= $(EXAMPLE_CXXFLAGS) -no-pie
STARRY_BENCH_CXXFLAGS ?= $(STARRY_EXAMPLE_CXXFLAGS) -O2
HOSTCC 			?= cc
HOSTCXX 		?= c++
HOST_CFLAGS 	?= -I$(INCLUDE_DIR) -Wall -Wextra -std=c11
ifneq ($(strip $(AXIVC_BENCH_ITERATIONS)),)
BENCH_DEFINES 	:= -DAXIVC_BENCH_ITERATIONS=$(AXIVC_BENCH_ITERATIONS)
endif
STARRY_EXAMPLE_CXXFLAGS += $(BENCH_DEFINES)
ZEPHYR_CXXFLAGS += $(BENCH_DEFINES)

.PHONY: all lib ulib examples demo linux-app linux-artifacts artifacts image starry-orangepi zephyr-starry-artifacts zephyr-starry-benchmark-artifacts stage-rootfs clean-linux clean-dist driver driver-clean zephyr-samples zephyr-publisher zephyr-subscriber zephyr-pingpong zephyr-starry zephyr-starry-benchmark install uninstall check check-uapi check-zephyr-glue output_dir clean rebuild
all: lib examples

lib ulib: output_dir $(LIB_STATIC) $(LIB_SHARED) $(PKG_CONFIG_FILE)
examples demo: output_dir $(EXAMPLE_BIN)
linux-artifacts:
	$(MAKE) linux-app
	$(MAKE) driver
artifacts: linux-artifacts zephyr-samples
linux-app:
	$(MAKE) clean-linux
	$(MAKE) all
image:
	$(MAKE) linux-app
	$(MAKE) zephyr-subscriber
	$(MAKE) stage-rootfs STAGE_DRIVER=0 STAGE_ZEPHYR_SAMPLES=subscriber
	@echo
	@echo "zephyr image located at  $(DIST_DIR)/rootfs/zephyr/subscriber/zephyr.bin"
	@echo "linux artifacts located at $(DIST_DIR)/rootfs/usr/bin/axivc-pub"
starry-orangepi:
	STARRY_CONFIG="$(STARRY_CONFIG)" STARRY_IMAGE_OUT="$(STARRY_IMAGE_OUT)" STARRY_LOG="$(STARRY_LOG)" $(MAKEFILE_DIR)scripts/build-starry-orangepi-image.sh build
zephyr-starry-artifacts:
	$(MAKE) all
	$(MAKE) zephyr-starry ZEPHYR_BOARD="$(ORANGEPI_ZEPHYR_BOARD)" ZEPHYR_BUILD_ROOT="$(ORANGEPI_ZEPHYR_BUILD_ROOT)"
	$(MAKE) stage-rootfs STAGE_DRIVER=0 STAGE_ZEPHYR_SAMPLES=zephyr-starry ZEPHYR_BUILD_ROOT="$(ORANGEPI_ZEPHYR_BUILD_ROOT)"
	$(MAKE) starry-orangepi STARRY_LOG=Error
	@echo
	@echo "zephyr-starry image located at $(DIST_DIR)/rootfs/guest/zephyr/zephyr-starry.bin"
	@echo "starry image located at        $(DIST_DIR)/rootfs/guest/starry/orangepi-5-plus"
	@echo "starry demo located at          $(DIST_DIR)/rootfs/usr/bin/ivc-demo"
zephyr-starry-benchmark-artifacts:
	$(MAKE) clean-linux
	$(MAKE) all
	$(MAKE) zephyr-starry-benchmark ZEPHYR_BOARD="$(ORANGEPI_ZEPHYR_BOARD)" ZEPHYR_BUILD_ROOT="$(ORANGEPI_ZEPHYR_BUILD_ROOT)"
	$(MAKE) stage-rootfs STAGE_DRIVER=0 STAGE_ZEPHYR_SAMPLES=zephyr-starry-benchmark ZEPHYR_BUILD_ROOT="$(ORANGEPI_ZEPHYR_BUILD_ROOT)"
	$(MAKE) starry-orangepi STARRY_LOG=Error
	@echo
	@echo "zephyr-starry benchmark image located at $(DIST_DIR)/rootfs/guest/zephyr/zephyr-starry-benchmark.bin"
	@echo "starry image located at                  $(DIST_DIR)/rootfs/guest/starry/orangepi-5-plus"
	@echo "starry benchmark located at              $(DIST_DIR)/rootfs/usr/bin/ivc-starry-bench"

stage-rootfs:
	ZEPHYR_BUILD_ROOT="$(ZEPHYR_BUILD_ROOT)" STAGE_DRIVER="$(STAGE_DRIVER)" STAGE_ZEPHYR_SAMPLES="$(STAGE_ZEPHYR_SAMPLES)" $(MAKEFILE_DIR)scripts/stage-rootfs.sh
clean-linux:
	rm -rf $(BUILD_DIR)/src
	rm -rf $(BUILD_DIR)/examples
	rm -f $(LIB_STATIC) $(LIB_SHARED) $(PKG_CONFIG_FILE)
clean-dist:
	rm -rf $(DIST_DIR)
driver:
	@test -n "$(KDIR)" || { echo "KDIR=/path/to/target/linux/build is required for axvisor.ko" >&2; exit 1; }
	$(MAKE) -C $(DRIVER_DIR) CROSS_COMPILE=$(KERNEL_CROSS_COMPILE) ARCH=$(ARCH) KDIR=$(KDIR)
driver-clean:
	@test -n "$(KDIR)" || { echo "KDIR=/path/to/target/linux/build is required for driver-clean" >&2; exit 1; }
	$(MAKE) -C $(DRIVER_DIR) CROSS_COMPILE=$(KERNEL_CROSS_COMPILE) ARCH=$(ARCH) KDIR=$(KDIR) clean
zephyr-samples:
	ZEPHYR_BOARD="$(ZEPHYR_BOARD)" ZEPHYR_BUILD_ROOT="$(ZEPHYR_BUILD_ROOT)" $(MAKEFILE_DIR)scripts/build-zephyr-sample.sh $(ZEPHYR_SAMPLE)
zephyr-publisher:
	ZEPHYR_BOARD="$(ZEPHYR_BOARD)" ZEPHYR_BUILD_ROOT="$(ZEPHYR_BUILD_ROOT)" $(MAKEFILE_DIR)scripts/build-zephyr-sample.sh publisher
zephyr-subscriber:
	ZEPHYR_BOARD="$(ZEPHYR_BOARD)" ZEPHYR_BUILD_ROOT="$(ZEPHYR_BUILD_ROOT)" $(MAKEFILE_DIR)scripts/build-zephyr-sample.sh subscriber
zephyr-pingpong:
	ZEPHYR_BOARD="$(ZEPHYR_BOARD)" ZEPHYR_BUILD_ROOT="$(ZEPHYR_BUILD_ROOT)" $(MAKEFILE_DIR)scripts/build-zephyr-sample.sh pingpong
zephyr-starry:
	ZEPHYR_BOARD="$(ZEPHYR_BOARD)" ZEPHYR_BUILD_ROOT="$(ZEPHYR_BUILD_ROOT)" $(MAKEFILE_DIR)scripts/build-zephyr-sample.sh zephyr-starry
zephyr-starry-benchmark:
	AXIVC_BENCH_ITERATIONS="$(AXIVC_BENCH_ITERATIONS)" ZEPHYR_BOARD="$(ZEPHYR_BOARD)" ZEPHYR_BUILD_ROOT="$(ZEPHYR_BUILD_ROOT)" $(MAKEFILE_DIR)scripts/build-zephyr-sample.sh zephyr-starry-benchmark
install: lib
	$(INSTALL) -d $(DESTDIR)$(LIBDIR)
	$(INSTALL) -d $(DESTDIR)$(INCLUDEDIR)
	$(INSTALL) -d $(DESTDIR)$(PKGCONFIGDIR)
	$(INSTALL) -m 0644 $(LIB_STATIC) $(DESTDIR)$(LIBDIR)/
	$(INSTALL) -m 0755 $(LIB_SHARED) $(DESTDIR)$(LIBDIR)/
	cp -R $(INCLUDE_DIR)/axivc $(DESTDIR)$(INCLUDEDIR)/
	cp -R $(INCLUDE_DIR)/uapi $(DESTDIR)$(INCLUDEDIR)/
	$(INSTALL) -m 0644 $(PKG_CONFIG_FILE) $(DESTDIR)$(PKGCONFIGDIR)/
uninstall:
	rm -f $(DESTDIR)$(LIBDIR)/lib$(LIB_NAME).a
	rm -f $(DESTDIR)$(LIBDIR)/lib$(LIB_NAME).so
	rm -f $(DESTDIR)$(PKGCONFIGDIR)/$(LIB_NAME).pc
	rm -rf $(DESTDIR)$(INCLUDEDIR)/axivc
	rm -rf $(DESTDIR)$(INCLUDEDIR)/uapi
check: check-uapi check-zephyr-glue
check-uapi: output_dir $(LAYOUT_TEST_BIN)
	$(LAYOUT_TEST_BIN)
check-zephyr-glue:
	$(HOSTCC) $(ZEPHYR_CFLAGS) -fsyntax-only zephyr/drivers/virt/axivc/axivc_zephyr.c
	$(HOSTCC) $(ZEPHYR_CFLAGS) -fsyntax-only zephyr/drivers/virt/axivc/axivc_platform_stub.c
	$(HOSTCXX) $(ZEPHYR_CXXFLAGS) -fsyntax-only zephyr/samples/axivc/publisher/src/main.cpp
	$(HOSTCXX) $(ZEPHYR_CXXFLAGS) -fsyntax-only zephyr/samples/axivc/subscriber/src/main.cpp
	$(HOSTCXX) $(ZEPHYR_CXXFLAGS) -fsyntax-only zephyr/samples/axivc/pingpong/src/main.cpp
	$(HOSTCXX) $(ZEPHYR_CXXFLAGS) -fsyntax-only zephyr/samples/axivc/zephyr-starry/src/main.cpp
	$(HOSTCXX) $(ZEPHYR_CXXFLAGS) -fsyntax-only zephyr/samples/axivc/zephyr-starry-benchmark/src/main.cpp

$(LIB_STATIC): $(LIB_OBJ)
	$(CAR) rcs $@ $^

$(LIB_SHARED): $(LIB_OBJ)
	$(CCOMP) -shared -o $@ $^

$(PKG_CONFIG_FILE): output_dir
	@printf 'prefix=%s\n' '$(PREFIX)' > $@
	@printf 'libdir=%s\n' '$(LIBDIR)' >> $@
	@printf 'includedir=%s\n\n' '$(INCLUDEDIR)' >> $@
	@printf 'Name: axivc\n' >> $@
	@printf 'Description: AxVisor inter-VM shared-memory communication library\n' >> $@
	@printf 'Version: 0.1.0\n' >> $@
	@printf 'Libs: -L$${libdir} -laxivc\n' >> $@
	@printf 'Cflags: -I$${includedir}\n' >> $@

$(BUILD_DIR)/src/%.o: $(SRC_DIR)/%.c
	$(CCOMP) $(LIB_CFLAGS) -c $< -o $@

$(BUILD_DIR)/examples/axivc-pub: $(EXAMPLE_SRC_DIR)/publish.cpp $(LIB_STATIC)
	$(CXXCOMP) $(EXAMPLE_CXXFLAGS) -o $@ $< -L$(BUILD_DIR) -l$(LIB_NAME)

$(BUILD_DIR)/examples/axivc-sub: $(EXAMPLE_SRC_DIR)/subscribe.cpp $(LIB_STATIC)
	$(CXXCOMP) $(EXAMPLE_CXXFLAGS) -o $@ $< -L$(BUILD_DIR) -l$(LIB_NAME)

$(BUILD_DIR)/examples/axivc-pingpong: $(EXAMPLE_SRC_DIR)/pingpong.cpp $(LIB_STATIC)
	$(CXXCOMP) $(EXAMPLE_CXXFLAGS) -o $@ $< -L$(BUILD_DIR) -l$(LIB_NAME)

$(BUILD_DIR)/examples/ivc-demo: $(EXAMPLE_SRC_DIR)/ivc_demo.cpp $(LIB_STATIC)
	$(CXXCOMP) $(STARRY_EXAMPLE_CXXFLAGS) -o $@ $< -L$(BUILD_DIR) -l$(LIB_NAME)

$(BUILD_DIR)/examples/ivc-starry-bench: $(EXAMPLE_SRC_DIR)/starry_benchmark.cpp $(LIB_STATIC)
	$(CXXCOMP) $(STARRY_BENCH_CXXFLAGS) -o $@ $< -L$(BUILD_DIR) -l$(LIB_NAME)

$(LAYOUT_TEST_BIN): $(LAYOUT_TEST_SRC)
	@mkdir -p $(BUILD_DIR)/tests
	$(HOSTCC) $(HOST_CFLAGS) -o $@ $<

output_dir:
	@mkdir -p $(BUILD_DIR)/src
	@mkdir -p $(BUILD_DIR)/examples
	@mkdir -p $(BUILD_DIR)/tests

clean:
	rm -rf $(BUILD_DIR)

rebuild: clean all
