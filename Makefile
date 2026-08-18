# Makefile for the AXIVC SDK user library, examples, and ABI checks.

# Basic information
LIB_NAME 		:= axivc

# Architecture and cross-compilation settings
ARCH 			?= arm64
CROSS 			?= aarch64-linux-musl-
CCOMP 			?= $(CROSS)gcc
CAR 			?= $(CROSS)ar
KERNEL_CROSS_COMPILE ?= aarch64-linux-gnu-

# Input, output, and kernel dependency directories
MAKEFILE_DIR 	:= $(dir $(abspath $(lastword $(MAKEFILE_LIST))))

BUILD_DIR 		?= $(MAKEFILE_DIR)build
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

# Source files and outputs
LIB_SRC 		:= $(wildcard $(SRC_DIR)/*.c)
LIB_OBJ 		:= $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/src/%.o,$(LIB_SRC))
LIB_STATIC		:= $(BUILD_DIR)/lib$(LIB_NAME).a
LIB_SHARED		:= $(BUILD_DIR)/lib$(LIB_NAME).so
PKG_CONFIG_FILE := $(BUILD_DIR)/$(LIB_NAME).pc

EXAMPLE_BIN 	:= $(BUILD_DIR)/examples/axivc-pub \
				   $(BUILD_DIR)/examples/axivc-sub \
				   $(BUILD_DIR)/examples/axivc-pingpong

LAYOUT_TEST_SRC := $(TEST_SRC_DIR)/axivc_region_layout_test.c
LAYOUT_TEST_BIN := $(BUILD_DIR)/tests/axivc_region_layout_test


# Compiler flags
CFLAGS 			?= -I$(INCLUDE_DIR)
LIB_CFLAGS 		?= $(CFLAGS) -Wall -Wextra -Os -s -Wl,--gc-sections -fPIC
EXAMPLE_CFLAGS 	?= $(CFLAGS) -Wall -Wextra -Os -s -Wl,--gc-sections -static
HOSTCC 			?= cc
HOST_CFLAGS 	?= -I$(INCLUDE_DIR) -Wall -Wextra -std=c11

.PHONY: all lib ulib examples demo driver driver-clean install uninstall check-uapi output_dir clean rebuild
all: lib examples

lib ulib: output_dir $(LIB_STATIC) $(LIB_SHARED) $(PKG_CONFIG_FILE)
examples demo: output_dir $(EXAMPLE_BIN)
driver:
	$(MAKE) -C $(DRIVER_DIR) CROSS_COMPILE=$(KERNEL_CROSS_COMPILE) ARCH=$(ARCH)
driver-clean:
	$(MAKE) -C $(DRIVER_DIR) CROSS_COMPILE=$(KERNEL_CROSS_COMPILE) ARCH=$(ARCH) clean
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
check-uapi: output_dir $(LAYOUT_TEST_BIN)
	$(LAYOUT_TEST_BIN)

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

$(BUILD_DIR)/examples/axivc-pub: $(EXAMPLE_SRC_DIR)/publish.c $(LIB_STATIC)
	$(CCOMP) $(EXAMPLE_CFLAGS) -o $@ $< -L$(BUILD_DIR) -l$(LIB_NAME)

$(BUILD_DIR)/examples/axivc-sub: $(EXAMPLE_SRC_DIR)/subscribe.c $(LIB_STATIC)
	$(CCOMP) $(EXAMPLE_CFLAGS) -o $@ $< -L$(BUILD_DIR) -l$(LIB_NAME)

$(BUILD_DIR)/examples/axivc-pingpong: $(EXAMPLE_SRC_DIR)/pingpong.c $(LIB_STATIC)
	$(CCOMP) $(EXAMPLE_CFLAGS) -o $@ $< -L$(BUILD_DIR) -l$(LIB_NAME)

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
