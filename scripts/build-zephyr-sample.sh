#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" >/dev/null 2>&1 && pwd -P)
ROOT_DIR=$(cd "${SCRIPT_DIR}/.." && pwd -P)

ZEPHYR_REPO_URL="${ZEPHYR_REPO_URL:-https://github.com/zephyrproject-rtos/zephyr.git}"
ZEPHYR_REF="${ZEPHYR_REF:-30bef2a126198f73ecc1f8a90590579e03379b18}"
ZEPHYR_BASE="${ZEPHYR_BASE:-${ROOT_DIR}/.deps/zephyr}"
ZEPHYR_PATCH_DIR="${ZEPHYR_PATCH_DIR:-${ROOT_DIR}/patches/zephyr}"
ZEPHYR_APPLY_PATCHES="${ZEPHYR_APPLY_PATCHES:-1}"
ZEPHYR_BOARD="${ZEPHYR_BOARD:-qemu_cortex_a53}"
ZEPHYR_SDK_VERSION="${ZEPHYR_SDK_VERSION:-1.0.1}"
ZEPHYR_SDK_DIR="${ZEPHYR_SDK_DIR:-${ROOT_DIR}/.deps/zephyr-sdk}"
ZEPHYR_SDK_URL="${ZEPHYR_SDK_URL:-https://github.com/zephyrproject-rtos/sdk-ng/releases/download/v${ZEPHYR_SDK_VERSION}/toolchain_gnu_linux-x86_64_aarch64-zephyr-elf.tar.xz}"
ZEPHYR_TOOLCHAIN_VARIANT="${ZEPHYR_TOOLCHAIN_VARIANT:-cross-compile}"
ZEPHYR_CROSS_COMPILE="${ZEPHYR_CROSS_COMPILE:-${ZEPHYR_SDK_DIR}/bin/aarch64-zephyr-elf-}"
ZEPHYR_BUILD_ROOT="${ZEPHYR_BUILD_ROOT:-${ROOT_DIR}/build/zephyr}"
ZEPHYR_EXTRA_CMAKE_ARGS="${ZEPHYR_EXTRA_CMAKE_ARGS:-}"

info()
{
	printf '[INFO] %s\n' "$*"
}

die()
{
	printf '[ERROR] %s\n' "$*" >&2
	exit 1
}

ensure_python_requirements()
{
	if python3 -c 'import pykwalify.core, yaml, west' >/dev/null 2>&1; then
		return 0
	fi

	info "Installing Zephyr Python requirements for default python3"
	python3 -m pip install -r "${ZEPHYR_BASE}/scripts/requirements-base.txt"
}

fetch_zephyr()
{
	local dst="$1"
	local parent

	parent=$(dirname -- "${dst}")
	mkdir -p "${parent}"
	info "Fetching Zephyr from ${ZEPHYR_REPO_URL} into ${dst}"

	git init "${dst}"
	git -C "${dst}" remote add origin "${ZEPHYR_REPO_URL}"
	if [[ -n "${ZEPHYR_REF}" ]]; then
		if git -C "${dst}" fetch --depth 1 origin "${ZEPHYR_REF}"; then
			git -C "${dst}" checkout --detach FETCH_HEAD
		else
			git -C "${dst}" fetch origin
			git -C "${dst}" checkout "${ZEPHYR_REF}"
		fi
	else
		git -C "${dst}" fetch --depth 1 origin
		git -C "${dst}" checkout --detach FETCH_HEAD
	fi
}

is_managed_zephyr_source()
{
	[[ "$(cd "$(dirname -- "${ZEPHYR_BASE}")" >/dev/null 2>&1 && pwd -P)/$(basename -- "${ZEPHYR_BASE}")" == "${ROOT_DIR}/.deps/zephyr" ]]
}

checkout_zephyr_ref()
{
	if [[ -z "${ZEPHYR_REF}" ]]; then
		return 0
	fi

	if ! is_managed_zephyr_source; then
		return 0
	fi

	info "Checking out Zephyr ref ${ZEPHYR_REF}"
	git -C "${ZEPHYR_BASE}" fetch --quiet --no-tags --depth 1 origin "${ZEPHYR_REF}" || true
	if git -C "${ZEPHYR_BASE}" cat-file -e "${ZEPHYR_REF}^{tree}" >/dev/null 2>&1; then
		git -C "${ZEPHYR_BASE}" checkout --quiet --force "${ZEPHYR_REF}"
	else
		git -C "${ZEPHYR_BASE}" checkout --quiet --force FETCH_HEAD
	fi
	git -C "${ZEPHYR_BASE}" clean -fd --quiet
	rm -rf -- "${ZEPHYR_BASE}/.patch_stamps"
}

download_file()
{
	local url="$1"
	local out="$2"

	if command -v curl >/dev/null 2>&1; then
		curl -L --fail --retry 3 -o "${out}" "${url}"
	elif command -v wget >/dev/null 2>&1; then
		wget -O "${out}" "${url}"
	else
		die "curl or wget is required to download ${url}"
	fi
}

fetch_zephyr_sdk()
{
	local archive
	local tmpdir

	tmpdir=$(mktemp -d)
	archive="${tmpdir}/zephyr-sdk.tar.xz"

	info "Fetching Zephyr SDK toolchain from ${ZEPHYR_SDK_URL}"
	download_file "${ZEPHYR_SDK_URL}" "${archive}"

	info "Extracting Zephyr SDK toolchain into ${ZEPHYR_SDK_DIR}"
	mkdir -p "${ZEPHYR_SDK_DIR}"
	tar -C "${ZEPHYR_SDK_DIR}" -xf "${archive}" --strip-components=1
	rm -rf -- "${tmpdir}"
}

patch_stamp_name()
{
	local patch_file="$1"

	printf '%s.applied' "$(basename -- "${patch_file}")"
}

apply_patch_file()
{
	local patch_file="$1"
	local stamp_dir="${ZEPHYR_BASE}/.patch_stamps"
	local stamp="${stamp_dir}/$(patch_stamp_name "${patch_file}")"
	local plevel

	if [[ -f "${stamp}" ]]; then
		info "Skipping Zephyr patch $(basename -- "${patch_file}") (stamp exists)"
		return 0
	fi

	info "Applying Zephyr patch $(basename -- "${patch_file}")"
	mkdir -p "${stamp_dir}"

	if git -C "${ZEPHYR_BASE}" apply --check "${patch_file}" >/dev/null 2>&1; then
		git -C "${ZEPHYR_BASE}" apply "${patch_file}"
		: >"${stamp}"
		return 0
	fi

	if git -C "${ZEPHYR_BASE}" apply --reverse --check "${patch_file}" >/dev/null 2>&1; then
		info "Zephyr patch $(basename -- "${patch_file}") is already applied"
		: >"${stamp}"
		return 0
	fi

	for plevel in 1 0; do
		if (cd "${ZEPHYR_BASE}" && patch -p"${plevel}" --dry-run < "${patch_file}") >/dev/null 2>&1; then
			(cd "${ZEPHYR_BASE}" && patch -p"${plevel}" < "${patch_file}")
			: >"${stamp}"
			return 0
		fi
	done

	die "Cannot apply Zephyr patch: ${patch_file}"
}

apply_zephyr_patches()
{
	local patches=()
	local patch_file

	[[ "${ZEPHYR_APPLY_PATCHES}" == "1" ]] || return 0
	[[ -n "${ZEPHYR_PATCH_DIR}" ]] || return 0
	[[ -d "${ZEPHYR_PATCH_DIR}" ]] || return 0

	shopt -s nullglob
	patches=("${ZEPHYR_PATCH_DIR}"/*.patch "${ZEPHYR_PATCH_DIR}"/*.diff)
	shopt -u nullglob

	if (( ${#patches[@]} == 0 )); then
		info "No Zephyr patches found in ${ZEPHYR_PATCH_DIR}"
		return 0
	fi

	if [[ -d "${ZEPHYR_BASE}/.patch_stamps" ]] &&
	   find "${ZEPHYR_BASE}/.patch_stamps" -type f -print -quit | grep -q .; then
		info "Detected previously applied Zephyr patches"
	fi

	for patch_file in "${patches[@]}"; do
		apply_patch_file "${patch_file}"
	done
}

ensure_zephyr_source()
{
	if [[ -f "${ZEPHYR_BASE}/CMakeLists.txt" &&
	      -f "${ZEPHYR_BASE}/scripts/zephyr_module.py" ]]; then
		info "Using Zephyr source at ${ZEPHYR_BASE}"
		if [[ ! -d "${ZEPHYR_BASE}/.patch_stamps" ]] ||
		   ! find "${ZEPHYR_BASE}/.patch_stamps" -type f -print -quit | grep -q .; then
			checkout_zephyr_ref
		fi
		apply_zephyr_patches
		return 0
	fi

	if [[ -e "${ZEPHYR_BASE}" ]]; then
		if [[ -d "${ZEPHYR_BASE}" ]] && [[ -z "$(find "${ZEPHYR_BASE}" -mindepth 1 -maxdepth 1 -print -quit)" ]]; then
			fetch_zephyr "${ZEPHYR_BASE}"
		else
			die "Path exists but is not a Zephyr tree: ${ZEPHYR_BASE}"
		fi
	else
		fetch_zephyr "${ZEPHYR_BASE}"
	fi

	if [[ ! -f "${ZEPHYR_BASE}/CMakeLists.txt" ||
	      ! -f "${ZEPHYR_BASE}/scripts/zephyr_module.py" ]]; then
		die "Fetched repository is not a valid Zephyr tree: ${ZEPHYR_BASE}"
	fi

	apply_zephyr_patches
}

ensure_toolchain()
{
	if [[ -x "${ZEPHYR_CROSS_COMPILE}gcc" ]]; then
		info "Using Zephyr SDK toolchain at ${ZEPHYR_CROSS_COMPILE}"
		return 0
	fi

	if [[ -e "${ZEPHYR_SDK_DIR}" ]] &&
	   find "${ZEPHYR_SDK_DIR}" -mindepth 1 -maxdepth 1 -print -quit | grep -q .; then
		die "Path exists but is not a usable Zephyr SDK: ${ZEPHYR_SDK_DIR}"
	fi

	fetch_zephyr_sdk

	if [[ ! -x "${ZEPHYR_CROSS_COMPILE}gcc" ]]; then
		die "Fetched Zephyr SDK toolchain does not contain ${ZEPHYR_CROSS_COMPILE}gcc"
	fi
}

build_sample()
{
	local sample="$1"
	local app_dir="${ROOT_DIR}/zephyr/samples/axivc/${sample}"
	local build_dir="${ZEPHYR_BUILD_ROOT}/${sample}"
	local overlay_file="${app_dir}/boards/${ZEPHYR_BOARD}.overlay"
	local cmake_args=()
	local env_args=("ZEPHYR_BASE=${ZEPHYR_BASE}")

	[[ -f "${app_dir}/CMakeLists.txt" ]] ||
		die "Unknown AXIVC Zephyr sample: ${sample}"

	info "Configuring AXIVC Zephyr sample ${sample}"
	mkdir -p "${build_dir}"

	if [[ -n "${ZEPHYR_EXTRA_CMAKE_ARGS}" ]]; then
		# shellcheck disable=SC2206
		cmake_args=(${ZEPHYR_EXTRA_CMAKE_ARGS})
	fi

	cmake_args+=("-DCROSS_COMPILE=${ZEPHYR_CROSS_COMPILE}")
	if [[ -f "${overlay_file}" ]]; then
		info "Using devicetree overlay ${overlay_file}"
		cmake_args+=("-DEXTRA_DTC_OVERLAY_FILE=${overlay_file}")
	fi

	env "${env_args[@]}" cmake -S "${app_dir}" -B "${build_dir}" -GNinja \
		-DBOARD="${ZEPHYR_BOARD}" \
		-DZEPHYR_MODULES="${ROOT_DIR}" \
		-DZEPHYR_TOOLCHAIN_VARIANT="${ZEPHYR_TOOLCHAIN_VARIANT}" \
		"${cmake_args[@]}"

	info "Building AXIVC Zephyr sample ${sample}"
	ninja -C "${build_dir}"
}

usage()
{
	cat <<EOF
Usage:
  scripts/build-zephyr-sample.sh [publisher|subscriber|pingpong|zephyr-starry|zephyr-starry-benchmark|all]

Environment:
  ZEPHYR_BASE             Local Zephyr path. Default: ${ROOT_DIR}/.deps/zephyr
  ZEPHYR_REPO_URL         Remote Zephyr repo. Default: https://github.com/zephyrproject-rtos/zephyr.git
  ZEPHYR_REF              Ref to fetch on first clone. Default: ${ZEPHYR_REF}
  ZEPHYR_PATCH_DIR        Zephyr patch directory. Default: ${ROOT_DIR}/patches/zephyr
  ZEPHYR_APPLY_PATCHES    Apply Zephyr patches. Default: 1
  ZEPHYR_SDK_DIR          Local Zephyr SDK toolchain path. Default: ${ROOT_DIR}/.deps/zephyr-sdk
  ZEPHYR_SDK_URL          Zephyr SDK toolchain archive URL. Default: ${ZEPHYR_SDK_URL}
  ZEPHYR_BOARD            Zephyr board. Default: qemu_cortex_a53
  ZEPHYR_CROSS_COMPILE    Toolchain prefix. Default: ${ZEPHYR_CROSS_COMPILE}
  ZEPHYR_BUILD_ROOT       Build root. Default: ${ROOT_DIR}/build/zephyr
EOF
}

main()
{
	local target="${1:-all}"

	case "${target}" in
		help|-h|--help)
			usage
			return 0
			;;
		publisher|subscriber|pingpong|zephyr-starry|zephyr-starry-benchmark|all)
			;;
		*)
			die "Unknown target: ${target}"
			;;
	esac

	ensure_zephyr_source
	ensure_python_requirements
	ensure_toolchain

	if [[ "${target}" == "all" ]]; then
		build_sample publisher
		build_sample subscriber
		build_sample pingpong
		build_sample zephyr-starry
		build_sample zephyr-starry-benchmark
	else
		build_sample "${target}"
	fi
}

main "$@"
