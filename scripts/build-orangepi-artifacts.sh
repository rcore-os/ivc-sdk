#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" >/dev/null 2>&1 && pwd -P)
ROOT_DIR=$(cd "${SCRIPT_DIR}/.." && pwd -P)

ARCH="${ARCH:-arm64}"
CROSS="${CROSS:-aarch64-linux-musl-}"
KERNEL_CROSS_COMPILE="${KERNEL_CROSS_COMPILE:-aarch64-linux-gnu-}"

KERNEL_REPO_URL="${KERNEL_REPO_URL:-https://github.com/orangepi-xunlong/linux-orangepi.git}"
KERNEL_REF="${KERNEL_REF:-orange-pi-6.1-rk35xx}"
KERNEL_RELEASE="${KERNEL_RELEASE:-6.1.99-rockchip-rk3588}"
KERNEL_LOCALVERSION="${KERNEL_LOCALVERSION:--rockchip-rk3588}"
KERNEL_BUILD_DIR="${KERNEL_BUILD_DIR:-${ROOT_DIR}/.deps/linux-orangepi-rk3588}"
KDIR="${KDIR:-${KERNEL_BUILD_DIR}}"
ORANGEPI_BUILD_REPO_URL="${ORANGEPI_BUILD_REPO_URL:-https://github.com/orangepi-xunlong/orangepi-build.git}"
ORANGEPI_BUILD_REF="${ORANGEPI_BUILD_REF:-a616d6f7cf06fcc2e708191930f5aa9eb2193115}"
ORANGEPI_BUILD_DIR="${ORANGEPI_BUILD_DIR:-${ROOT_DIR}/.deps/orangepi-build}"
ORANGEPI_KERNEL_CONFIG="${ORANGEPI_KERNEL_CONFIG:-linux-rockchip-rk3588-current}"
BUILTIN_KERNEL_CONFIG="${BUILTIN_KERNEL_CONFIG:-${ROOT_DIR}/configs/orangepi/${ORANGEPI_KERNEL_CONFIG}.config}"
KERNEL_CONFIG_SOURCE="${KERNEL_CONFIG_SOURCE:-builtin}"
KERNEL_CONFIG_CACHE="${KERNEL_CONFIG_CACHE:-${ROOT_DIR}/.deps/${ORANGEPI_KERNEL_CONFIG}.config}"
KERNEL_CONFIG="${KERNEL_CONFIG:-}"
BOARD_SSH="${BOARD_SSH:-root@10.3.10.35}"
BOARD_KERNEL_CONFIG="${BOARD_KERNEL_CONFIG:-/boot/config-${KERNEL_RELEASE}}"

ZEPHYR_BOARD="${ZEPHYR_BOARD:-orangepi_5_plus_rk3588}"
ZEPHYR_BUILD_ROOT="${ZEPHYR_BUILD_ROOT:-${ROOT_DIR}/build/zephyr-orangepi}"
ZEPHYR_SAMPLE="${ZEPHYR_SAMPLE:-subscriber}"
ORANGEPI_LINUX_IMAGE_OUT="${ORANGEPI_LINUX_IMAGE_OUT:-${ROOT_DIR}/build/orangepi/linux/orangepi-5-plus}"
JOBS="${JOBS:-$(nproc)}"

SKIP_KERNEL_FETCH="${SKIP_KERNEL_FETCH:-0}"
SKIP_KERNEL_PREPARE="${SKIP_KERNEL_PREPARE:-0}"
SKIP_LINUX_IMAGE_BUILD="${SKIP_LINUX_IMAGE_BUILD:-0}"
SKIP_LINUX_BUILD="${SKIP_LINUX_BUILD:-0}"
SKIP_ZEPHYR_BUILD="${SKIP_ZEPHYR_BUILD:-0}"
KBUILD_MODPOST_WARN="${KBUILD_MODPOST_WARN:-1}"

info()
{
	printf '[INFO] %s\n' "$*"
}

warn()
{
	printf '[WARN] %s\n' "$*" >&2
}

die()
{
	printf '[ERROR] %s\n' "$*" >&2
	exit 1
}

usage()
{
	cat <<EOF
用法：
  scripts/build-orangepi-artifacts.sh

一键构建 Orange Pi 5 Plus AXIVC 产物：
  1. 准备 Linux 内核构建目录，用于构建 axvisor.ko
  2. 构建 Linux 客户机内核镜像
  3. 构建 Linux 用户态程序和 axvisor.ko
  4. 构建 Zephyr 订阅端镜像

常用环境变量：
  KDIR                    已有的 Linux 内核源码/构建目录。默认：${ROOT_DIR}/.deps/linux-orangepi-rk3588
  KERNEL_CONFIG           本机内核配置文件，会复制到 KDIR/.config。
  KERNEL_CONFIG_SOURCE    内核配置来源：builtin、orangepi-build、existing 或 board。默认：builtin
  BUILTIN_KERNEL_CONFIG   仓库内置内核配置路径。默认：${BUILTIN_KERNEL_CONFIG}
  ORANGEPI_KERNEL_CONFIG  Orange Pi 内核配置名。默认：${ORANGEPI_KERNEL_CONFIG}
  ORANGEPI_BUILD_REPO_URL KERNEL_CONFIG_SOURCE=orangepi-build 时使用的构建仓库。默认：${ORANGEPI_BUILD_REPO_URL}
  ORANGEPI_BUILD_REF      KERNEL_CONFIG_SOURCE=orangepi-build 时使用的构建仓库版本。默认：${ORANGEPI_BUILD_REF}
  ORANGEPI_BUILD_DIR      KERNEL_CONFIG_SOURCE=orangepi-build 时使用的构建仓库本地路径。默认：${ORANGEPI_BUILD_DIR}
  BOARD_SSH               KERNEL_CONFIG_SOURCE=board 时使用的开发板 SSH 地址。默认：root@10.3.10.35
  BOARD_KERNEL_CONFIG     KERNEL_CONFIG_SOURCE=board 时开发板上的内核配置路径。默认：/boot/config-${KERNEL_RELEASE}
  KERNEL_REPO_URL         Orange Pi 内核仓库。默认：${KERNEL_REPO_URL}
  KERNEL_REF              Orange Pi 内核分支或提交。默认：${KERNEL_REF}
  KERNEL_RELEASE          期望的内核版本。默认：${KERNEL_RELEASE}
  KERNEL_LOCALVERSION     内核 prepare 使用的 LOCALVERSION。默认：${KERNEL_LOCALVERSION}
  ORANGEPI_LINUX_IMAGE_OUT Linux 客户机内核镜像输出路径。默认：${ORANGEPI_LINUX_IMAGE_OUT}
  JOBS                    并行构建任务数。默认：$(nproc)
  CROSS                   用户态程序工具链前缀。默认：${CROSS}
  KERNEL_CROSS_COMPILE    内核模块工具链前缀。默认：${KERNEL_CROSS_COMPILE}
  ZEPHYR_BOARD            Zephyr board。默认：${ZEPHYR_BOARD}
  ZEPHYR_BUILD_ROOT       Zephyr 构建目录。默认：${ZEPHYR_BUILD_ROOT}
  ZEPHYR_SAMPLE           Zephyr 示例。默认：${ZEPHYR_SAMPLE}

可选开关：
  SKIP_KERNEL_FETCH=1     KDIR 不存在时不拉取内核源码。
  SKIP_KERNEL_PREPARE=1   不执行 olddefconfig/modules_prepare。
  SKIP_LINUX_IMAGE_BUILD=1 不构建 Linux 客户机内核镜像。
  SKIP_LINUX_BUILD=1      不构建 Linux 示例程序和驱动。
  SKIP_ZEPHYR_BUILD=1     不构建 Zephyr 示例。
EOF
}

fetch_git_ref()
{
	local repo_url="$1"
	local dst="$2"
	local ref="$3"

	mkdir -p "$(dirname -- "${dst}")"
	git init "${dst}"
	git -C "${dst}" remote add origin "${repo_url}"

	if [[ -n "${ref}" ]]; then
		if git -C "${dst}" fetch --depth 1 origin "${ref}"; then
			git -C "${dst}" checkout --detach FETCH_HEAD
		else
			git -C "${dst}" fetch origin
			git -C "${dst}" checkout "${ref}"
		fi
	else
		git -C "${dst}" fetch --depth 1 origin
		git -C "${dst}" checkout --detach FETCH_HEAD
	fi
}

ensure_kernel_source()
{
	if [[ -f "${KDIR}/Makefile" && -d "${KDIR}/arch/${ARCH}" ]]; then
		info "Using Linux kernel source at ${KDIR}"
		return 0
	fi

	if [[ "${SKIP_KERNEL_FETCH}" == "1" ]]; then
		die "KDIR is not a Linux kernel tree and SKIP_KERNEL_FETCH=1: ${KDIR}"
	fi

	if [[ -e "${KDIR}" ]]; then
		if [[ -d "${KDIR}" ]] && [[ -z "$(find "${KDIR}" -mindepth 1 -maxdepth 1 -print -quit)" ]]; then
			:
		else
			die "Path exists but is not an empty directory or Linux kernel tree: ${KDIR}"
		fi
	fi

	info "Fetching Orange Pi Linux kernel from ${KERNEL_REPO_URL} into ${KDIR}"
	fetch_git_ref "${KERNEL_REPO_URL}" "${KDIR}" "${KERNEL_REF}"
}

ensure_orangepi_build_source()
{
	if [[ -f "${ORANGEPI_BUILD_DIR}/external/config/kernel/${ORANGEPI_KERNEL_CONFIG}.config" ]]; then
		info "Using Orange Pi build config source at ${ORANGEPI_BUILD_DIR}"
		return 0
	fi

	if [[ -e "${ORANGEPI_BUILD_DIR}" ]]; then
		if [[ -d "${ORANGEPI_BUILD_DIR}" ]] && [[ -z "$(find "${ORANGEPI_BUILD_DIR}" -mindepth 1 -maxdepth 1 -print -quit)" ]]; then
			:
		else
			die "Path exists but is not an empty directory or usable orangepi-build tree: ${ORANGEPI_BUILD_DIR}"
		fi
	fi

	info "Fetching Orange Pi build config source from ${ORANGEPI_BUILD_REPO_URL} into ${ORANGEPI_BUILD_DIR}"
	fetch_git_ref "${ORANGEPI_BUILD_REPO_URL}" "${ORANGEPI_BUILD_DIR}" "${ORANGEPI_BUILD_REF}"

	[[ -f "${ORANGEPI_BUILD_DIR}/external/config/kernel/${ORANGEPI_KERNEL_CONFIG}.config" ]] ||
		die "Orange Pi kernel config not found: ${ORANGEPI_BUILD_DIR}/external/config/kernel/${ORANGEPI_KERNEL_CONFIG}.config"
}

copy_orangepi_build_config()
{
	local src="${ORANGEPI_BUILD_DIR}/external/config/kernel/${ORANGEPI_KERNEL_CONFIG}.config"

	ensure_orangepi_build_source
	info "Copying ${ORANGEPI_KERNEL_CONFIG}.config from orangepi-build"
	mkdir -p "$(dirname -- "${KERNEL_CONFIG_CACHE}")"
	cp "${src}" "${KERNEL_CONFIG_CACHE}"
	cp "${KERNEL_CONFIG_CACHE}" "${KDIR}/.config"
}

copy_builtin_kernel_config()
{
	[[ -f "${BUILTIN_KERNEL_CONFIG}" ]] ||
		die "Built-in kernel config not found: ${BUILTIN_KERNEL_CONFIG}"

	info "Copying built-in Linux kernel config from ${BUILTIN_KERNEL_CONFIG}"
	mkdir -p "$(dirname -- "${KERNEL_CONFIG_CACHE}")"
	cp "${BUILTIN_KERNEL_CONFIG}" "${KERNEL_CONFIG_CACHE}"
	cp "${KERNEL_CONFIG_CACHE}" "${KDIR}/.config"
}

ensure_kernel_config()
{
	if [[ -n "${KERNEL_CONFIG}" ]]; then
		[[ -f "${KERNEL_CONFIG}" ]] || die "KERNEL_CONFIG does not exist: ${KERNEL_CONFIG}"
		info "Copying Linux kernel config from ${KERNEL_CONFIG}"
		cp "${KERNEL_CONFIG}" "${KDIR}/.config"
		return 0
	fi

	if [[ "${KERNEL_CONFIG_SOURCE}" == "existing" && -f "${KDIR}/.config" ]]; then
		info "Using existing Linux kernel config at ${KDIR}/.config"
		return 0
	fi

	if [[ "${KERNEL_CONFIG_SOURCE}" == "existing" ]]; then
		die "KERNEL_CONFIG_SOURCE=existing but ${KDIR}/.config does not exist"
	fi

	if [[ "${KERNEL_CONFIG_SOURCE}" == "builtin" ]]; then
		copy_builtin_kernel_config
		return 0
	fi

	if [[ "${KERNEL_CONFIG_SOURCE}" == "orangepi-build" ]]; then
		copy_orangepi_build_config
		return 0
	fi

	if [[ "${KERNEL_CONFIG_SOURCE}" == "board" ]]; then
		[[ -n "${BOARD_SSH}" ]] ||
			die "No kernel config found. Set KERNEL_CONFIG=/path/to/config or BOARD_SSH=user@host."

		info "Fetching Linux kernel config from ${BOARD_SSH}:${BOARD_KERNEL_CONFIG}"
		mkdir -p "$(dirname -- "${KERNEL_CONFIG_CACHE}")"
		scp "${BOARD_SSH}:${BOARD_KERNEL_CONFIG}" "${KERNEL_CONFIG_CACHE}"
		cp "${KERNEL_CONFIG_CACHE}" "${KDIR}/.config"
		return 0
	fi

	die "Unknown KERNEL_CONFIG_SOURCE: ${KERNEL_CONFIG_SOURCE} (expected builtin, orangepi-build, existing, or board)"
}

prepare_kernel_tree()
{
	local actual_release

	if [[ "${SKIP_KERNEL_PREPARE}" == "1" ]]; then
		info "Skipping Linux kernel prepare"
		return 0
	fi

	ensure_kernel_source
	ensure_kernel_config

	: >"${KDIR}/.scmversion"

	info "Preparing Linux kernel build tree"
	make -C "${KDIR}" \
		ARCH="${ARCH}" \
		CROSS_COMPILE="${KERNEL_CROSS_COMPILE}" \
		LOCALVERSION="${KERNEL_LOCALVERSION}" \
		olddefconfig

	make -C "${KDIR}" \
		ARCH="${ARCH}" \
		CROSS_COMPILE="${KERNEL_CROSS_COMPILE}" \
		LOCALVERSION="${KERNEL_LOCALVERSION}" \
		modules_prepare

	if [[ -f "${KDIR}/include/config/kernel.release" ]]; then
		actual_release=$(cat "${KDIR}/include/config/kernel.release")
		info "Prepared Linux kernel release: ${actual_release}"
		if [[ -n "${KERNEL_RELEASE}" && "${actual_release}" != "${KERNEL_RELEASE}" ]]; then
			warn "Expected ${KERNEL_RELEASE}, got ${actual_release}. Check KERNEL_LOCALVERSION/KERNEL_CONFIG before loading axvisor.ko."
		fi
	fi
}

build_linux_guest_image()
{
	local image="${KDIR}/arch/${ARCH}/boot/Image"

	if [[ "${SKIP_LINUX_IMAGE_BUILD}" == "1" ]]; then
		info "Skipping Linux guest kernel image build"
		return 0
	fi

	info "Building Linux guest kernel image"
	make -C "${KDIR}" \
		ARCH="${ARCH}" \
		CROSS_COMPILE="${KERNEL_CROSS_COMPILE}" \
		LOCALVERSION="${KERNEL_LOCALVERSION}" \
		-j"${JOBS}" \
		Image

	[[ -f "${image}" ]] || die "Linux guest kernel image was not produced: ${image}"

	mkdir -p "$(dirname -- "${ORANGEPI_LINUX_IMAGE_OUT}")"
	install -m 0644 "${image}" "${ORANGEPI_LINUX_IMAGE_OUT}"
}

build_linux_artifacts()
{
	if [[ "${SKIP_LINUX_BUILD}" == "1" ]]; then
		info "Skipping Linux examples and driver build"
		return 0
	fi

	info "Building Linux user programs and axvisor.ko"
	make -C "${ROOT_DIR}" examples driver \
		CROSS="${CROSS}" \
		ARCH="${ARCH}" \
		KERNEL_CROSS_COMPILE="${KERNEL_CROSS_COMPILE}" \
		KDIR="${KDIR}" \
		KBUILD_MODPOST_WARN="${KBUILD_MODPOST_WARN}"
}

build_zephyr_artifact()
{
	if [[ "${SKIP_ZEPHYR_BUILD}" == "1" ]]; then
		info "Skipping Zephyr build"
		return 0
	fi

	info "Building Zephyr ${ZEPHYR_SAMPLE} sample for ${ZEPHYR_BOARD}"
	ZEPHYR_BOARD="${ZEPHYR_BOARD}" \
	ZEPHYR_BUILD_ROOT="${ZEPHYR_BUILD_ROOT}" \
		"${ROOT_DIR}/scripts/build-zephyr-sample.sh" "${ZEPHYR_SAMPLE}"
}

print_outputs()
{
	cat <<EOF

构建产物：
  Linux 驱动：       ${ROOT_DIR}/driver/axvisor.ko
  Linux 发布端：     ${ROOT_DIR}/build/examples/axivc-pub
  Linux 客户机内核： ${ORANGEPI_LINUX_IMAGE_OUT}
  Zephyr 镜像：      ${ZEPHYR_BUILD_ROOT}/${ZEPHYR_SAMPLE}/zephyr/zephyr.bin
EOF
}

main()
{
	case "${1:-}" in
		help|-h|--help)
			usage
			return 0
			;;
		"")
			;;
		*)
			die "Unknown argument: $1"
			;;
	esac

	prepare_kernel_tree
	build_linux_guest_image
	build_linux_artifacts
	build_zephyr_artifact
	print_outputs
}

main "$@"
