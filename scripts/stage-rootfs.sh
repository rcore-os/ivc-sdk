#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" >/dev/null 2>&1 && pwd -P)
ROOT_DIR=$(cd "${SCRIPT_DIR}/.." && pwd -P)

BUILD_DIR="${BUILD_DIR:-${ROOT_DIR}/build}"
DIST_DIR="${DIST_DIR:-${ROOT_DIR}/dist}"
STAGE_DIR="${STAGE_DIR:-${DIST_DIR}/rootfs}"
ZEPHYR_BUILD_ROOT="${ZEPHYR_BUILD_ROOT:-${BUILD_DIR}/zephyr}"
STAGE_DRIVER="${STAGE_DRIVER:-1}"
STAGE_ZEPHYR_SAMPLES="${STAGE_ZEPHYR_SAMPLES:-publisher subscriber pingpong zephyr-starry zephyr-starry-benchmark}"
STAGE_ELF_ARCH="${STAGE_ELF_ARCH:-ARM aarch64}"
STAGE_SKIP_ARCH_CHECK="${STAGE_SKIP_ARCH_CHECK:-0}"

info()
{
	printf '[INFO] %s\n' "$*"
}

die()
{
	printf '[ERROR] %s\n' "$*" >&2
	exit 1
}

need_file()
{
	local path="$1"

	[[ -f "${path}" ]] || die "Required artifact is missing: ${path}"
}

check_elf_arch()
{
	local path="$1"
	local desc

	if [[ "${STAGE_SKIP_ARCH_CHECK}" == "1" ]]; then
		return 0
	fi

	desc=$(file -b "${path}")
	if [[ "${desc}" != *"${STAGE_ELF_ARCH}"* ]]; then
		die "Unexpected ELF architecture for ${path}: ${desc}; expected ${STAGE_ELF_ARCH}"
	fi
}

safe_reset_stage()
{
	[[ -n "${STAGE_DIR}" ]] || die "STAGE_DIR is empty"
	[[ "${STAGE_DIR}" != "/" ]] || die "Refusing to stage into /"

	rm -rf -- "${STAGE_DIR}"
	mkdir -p "${STAGE_DIR}"
}

install_if_present()
{
	local src="$1"
	local dst="$2"
	local mode="$3"

	if [[ -f "${src}" ]]; then
		install -D -m "${mode}" "${src}" "${dst}"
	fi
}

stage_linux_user()
{
	local bin

	need_file "${BUILD_DIR}/examples/axivc-pub"
	need_file "${BUILD_DIR}/examples/axivc-sub"
	need_file "${BUILD_DIR}/examples/axivc-pingpong"
	need_file "${BUILD_DIR}/libaxivc.so"

	for bin in axivc-pub axivc-sub axivc-pingpong; do
		check_elf_arch "${BUILD_DIR}/examples/${bin}"
		install -D -m 0755 \
			"${BUILD_DIR}/examples/${bin}" \
			"${STAGE_DIR}/usr/bin/${bin}"
	done
	check_elf_arch "${BUILD_DIR}/examples/ivc-demo"
	install -D -m 0755 \
		"${BUILD_DIR}/examples/ivc-demo" \
		"${STAGE_DIR}/usr/bin/ivc-demo"
	check_elf_arch "${BUILD_DIR}/examples/ivc-starry-bench"
	install -D -m 0755 \
		"${BUILD_DIR}/examples/ivc-starry-bench" \
		"${STAGE_DIR}/usr/bin/ivc-starry-bench"

	check_elf_arch "${BUILD_DIR}/libaxivc.so"
	install -D -m 0755 "${BUILD_DIR}/libaxivc.so" "${STAGE_DIR}/usr/lib/libaxivc.so"
}

stage_driver()
{
	need_file "${ROOT_DIR}/driver/axvisor.ko"
	check_elf_arch "${ROOT_DIR}/driver/axvisor.ko"

	install -D -m 0644 \
		"${ROOT_DIR}/driver/axvisor.ko" \
		"${STAGE_DIR}/root/ivc-sdk/axvisor.ko"
}

stage_zephyr_sample()
{
	local sample="$1"
	local src_dir="${ZEPHYR_BUILD_ROOT}/${sample}/zephyr"
	local dst_dir="${STAGE_DIR}/zephyr/${sample}"

	need_file "${src_dir}/zephyr.elf"
	check_elf_arch "${src_dir}/zephyr.elf"

	install -D -m 0644 "${src_dir}/zephyr.elf" "${dst_dir}/zephyr.elf"
	install_if_present "${src_dir}/zephyr.bin" "${dst_dir}/zephyr.bin" 0644
	install_if_present "${src_dir}/zephyr.map" "${dst_dir}/zephyr.map" 0644
	install_if_present "${src_dir}/.config" "${dst_dir}/zephyr.config" 0644
	install_if_present "${src_dir}/zephyr.bin" "${STAGE_DIR}/guest/zephyr/${sample}.bin" 0644
}

stage_test_readme()
{
	install -D -m 0644 /dev/stdin "${STAGE_DIR}/root/ivc-sdk/README-test.txt" <<'EOF'
AXIVC manual QEMU test files

Linux commands:
  insmod /root/ivc-sdk/axvisor.ko
  axivc-pub
  axivc-sub
  axivc-pingpong
  ivc-demo
  ivc-starry-bench

Zephyr images are staged under:
  /zephyr/publisher
  /zephyr/subscriber
  /zephyr/pingpong
  /zephyr/zephyr-starry
  /zephyr/zephyr-starry-benchmark

AxVisor guest payload paths are staged under:
  /guest/zephyr/<sample>.bin
EOF
}

main()
{
	local sample

	info "Staging AXIVC rootfs files into ${STAGE_DIR}"
	safe_reset_stage
	stage_linux_user
	if [[ "${STAGE_DRIVER}" == "1" ]]; then
		stage_driver
	else
		info "Skipping Linux driver staging"
	fi
	for sample in ${STAGE_ZEPHYR_SAMPLES}; do
		stage_zephyr_sample "${sample}"
	done
	stage_test_readme
	info "Rootfs staging tree is ready: ${STAGE_DIR}"
}

main "$@"
