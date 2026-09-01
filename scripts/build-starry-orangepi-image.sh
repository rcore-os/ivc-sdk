#!/usr/bin/env bash

set -euo pipefail

SCRIPT_DIR=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" >/dev/null 2>&1 && pwd -P)
ROOT_DIR=$(cd "${SCRIPT_DIR}/.." && pwd -P)

STARRY_REPO_URL="${STARRY_REPO_URL:-https://github.com/rcore-os/tgoskits.git}"
STARRY_REF="${STARRY_REF:-starryivc}"
STARRY_SRC_DIR="${STARRY_SRC_DIR:-${ROOT_DIR}/.deps/tgoskits-starry}"
STARRY_CONFIG="${STARRY_CONFIG:-os/StarryOS/configs/board/orangepi-5-plus.toml}"
STARRY_TARGET="${STARRY_TARGET:-}"
STARRY_LOG="${STARRY_LOG:-}"
STARRY_IMAGE_OUT="${STARRY_IMAGE_OUT:-${ROOT_DIR}/dist/rootfs/guest/starry/orangepi-5-plus}"
STARRY_RELEASE_DIR="${STARRY_RELEASE_DIR:-${ROOT_DIR}/dist/starry/orangepi-5-plus}"
STARRY_ARGS=()
STARRY_TEMP_CONFIG=""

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
  scripts/build-starry-orangepi-image.sh [build|clean] [options]

构建 Orange Pi 5 Plus StarryOS 客户机镜像，不依赖 tgosimages。

默认行为：
  - 拉取远端 ${STARRY_REPO_URL}
  - 使用 ref ${STARRY_REF}
  - 输出镜像到 ${STARRY_IMAGE_OUT}
  - 同步 release 产物到 ${STARRY_RELEASE_DIR}

选项：
  --repo-url <url>          tgoskits 仓库地址。默认：${STARRY_REPO_URL}
  --ref <commit-or-ref>     tgoskits 远端 ref。默认：${STARRY_REF}
  --src-dir <dir>           tgoskits 源码目录。默认：${STARRY_SRC_DIR}
  --config <path>           Starry build config，绝对路径或相对 tgoskits。默认：${STARRY_CONFIG}
  --image-out <path>        输出镜像路径。默认：${STARRY_IMAGE_OUT}
  --release-dir <dir>       release staging 目录，空字符串表示不生成。默认：${STARRY_RELEASE_DIR}
  STARRY_LOG=<level>        临时覆盖 Starry config 的 log 字段，不修改源码配置。

其余参数会原样传给 cargo xtask starry build。
EOF
}

parse_args()
{
	while [[ $# -gt 0 ]]; do
		case "$1" in
			--repo-url)
				STARRY_REPO_URL="$2"
				shift 2
				;;
			--ref)
				STARRY_REF="$2"
				shift 2
				;;
			--src-dir)
				STARRY_SRC_DIR="$2"
				shift 2
				;;
			--config|-c)
				STARRY_CONFIG="$2"
				shift 2
				;;
			--image-out)
				STARRY_IMAGE_OUT="$2"
				shift 2
				;;
			--release-dir)
				STARRY_RELEASE_DIR="$2"
				shift 2
				;;
			*)
				STARRY_ARGS+=("$1")
				shift
				;;
		esac
	done
}

ensure_tgoskits_source()
{
	if [[ -d "${STARRY_SRC_DIR}/.git" ]]; then
		if git -C "${STARRY_SRC_DIR}" remote get-url origin >/dev/null 2>&1; then
			git -C "${STARRY_SRC_DIR}" remote set-url origin "${STARRY_REPO_URL}"
		else
			git -C "${STARRY_SRC_DIR}" remote add origin "${STARRY_REPO_URL}"
		fi
		return 0
	fi

	if [[ -e "${STARRY_SRC_DIR}" ]]; then
		die "STARRY_SRC_DIR exists but is not a git repository: ${STARRY_SRC_DIR}"
	fi

	info "Cloning tgoskits: ${STARRY_REPO_URL} -> ${STARRY_SRC_DIR}"
	mkdir -p "$(dirname -- "${STARRY_SRC_DIR}")"
	git clone "${STARRY_REPO_URL}" "${STARRY_SRC_DIR}"
}

checkout_starry_ref()
{
	case "${STARRY_REF}" in
		local)
			die "STARRY_REF=local is disabled; set --repo-url and --ref to a remote ref"
			;;
		dev)
			info "Fetching latest tgoskits dev branch"
			git -C "${STARRY_SRC_DIR}" fetch --quiet --no-tags --depth=1 origin dev
			git -C "${STARRY_SRC_DIR}" checkout --quiet --detach FETCH_HEAD
			;;
		*)
			info "Checking out tgoskits ref: ${STARRY_REF}"
			git -C "${STARRY_SRC_DIR}" fetch --quiet --no-tags --depth=1 origin "${STARRY_REF}"
			git -C "${STARRY_SRC_DIR}" checkout --quiet --detach FETCH_HEAD
			;;
	esac
}

resolve_config()
{
	local config_path="$1"

	if [[ "${config_path}" == /* ]]; then
		printf '%s\n' "${config_path}"
	else
		printf '%s\n' "${STARRY_SRC_DIR}/${config_path}"
	fi
}

config_for_build()
{
	local config_path="$1"
	local rel_config

	if [[ -z "${STARRY_LOG}" ]]; then
		printf '%s\n' "${STARRY_CONFIG}"
		return 0
	fi

	rel_config=".ivc-sdk-starry-$(basename -- "${config_path}")"
	STARRY_TEMP_CONFIG="${STARRY_SRC_DIR}/${rel_config}"
	awk -v level="${STARRY_LOG}" '
		BEGIN { replaced = 0 }
		/^[[:space:]]*log[[:space:]]*=/ {
			print "log = \"" level "\"";
			replaced = 1;
			next;
		}
		{ print }
		END {
			if (!replaced)
				print "log = \"" level "\"";
		}
	' "${config_path}" > "${STARRY_TEMP_CONFIG}"
	printf '%s\n' "${rel_config}"
}

detect_build_target()
{
	local config_path="$1"

	if [[ -n "${STARRY_TARGET}" ]]; then
		printf '%s\n' "${STARRY_TARGET}"
		return 0
	fi

	sed -n 's/^[[:space:]]*target[[:space:]]*=[[:space:]]*"\([^"]*\)".*/\1/p' \
		"${config_path}" | head -n1
}

write_release_metadata()
{
	local image_path="$1"
	local image_name
	local source_commit

	[[ -n "${STARRY_RELEASE_DIR}" ]] || return 0

	image_name=$(basename -- "${STARRY_IMAGE_OUT}")
	source_commit=$(git -C "${STARRY_SRC_DIR}" rev-parse HEAD)
	mkdir -p "${STARRY_RELEASE_DIR}"
	install -m 0644 "${image_path}" "${STARRY_RELEASE_DIR}/${image_name}"
	(
		cd "${STARRY_RELEASE_DIR}"
		sha256sum "${image_name}" > SHA256SUMS
	)
	cat > "${STARRY_RELEASE_DIR}/manifest.toml" <<EOF
schema_version = 1
os = "starry"
platform = "orangepi-5-plus"
arch = "aarch64"
image = "${image_name}"
source_repository = "${STARRY_REPO_URL}"
source_commit = "${source_commit}"
build_config = "${STARRY_CONFIG}"
EOF
	info "StarryOS release staging: ${STARRY_RELEASE_DIR}"
}

build_starry()
{
	local config_path
	local target
	local artifact_path
	local build_cmd
	local build_config

	ensure_tgoskits_source
	checkout_starry_ref

	config_path=$(resolve_config "${STARRY_CONFIG}")
	[[ -f "${config_path}" ]] || die "StarryOS build config not found: ${config_path}"

	target=$(detect_build_target "${config_path}")
	[[ -n "${target}" ]] || die "StarryOS build target not found in config: ${config_path}"
	build_config=$(config_for_build "${config_path}")

	build_cmd=(cargo xtask starry build -c "${build_config}")
	build_cmd+=("${STARRY_ARGS[@]}")
	info "Building StarryOS image"
	info "EXEC: ${build_cmd[*]}"
	(
		cd "${STARRY_SRC_DIR}"
		"${build_cmd[@]}"
	)
	if [[ -n "${STARRY_TEMP_CONFIG}" ]]; then
		rm -f -- "${STARRY_TEMP_CONFIG}"
	fi

	artifact_path="${STARRY_SRC_DIR}/target/${target}/release/starryos.bin"
	[[ -f "${artifact_path}" ]] || die "StarryOS build artifact not found: ${artifact_path}"

	mkdir -p "$(dirname -- "${STARRY_IMAGE_OUT}")"
	install -m 0644 "${artifact_path}" "${STARRY_IMAGE_OUT}"
	info "StarryOS guest image: ${STARRY_IMAGE_OUT}"
	write_release_metadata "${artifact_path}"
}

clean_starry()
{
	info "Removing StarryOS image outputs"
	rm -f -- "${STARRY_IMAGE_OUT}"
	if [[ -n "${STARRY_RELEASE_DIR}" ]]; then
		rm -rf -- "${STARRY_RELEASE_DIR}"
	fi
}

main()
{
	local cmd="${1:-build}"

	case "${cmd}" in
		--*)
			parse_args "$@"
			build_starry
			;;
		-h|--help|help)
			usage
			;;
		build)
			shift || true
			parse_args "$@"
			build_starry
			;;
		clean)
			shift || true
			parse_args "$@"
			clean_starry
			;;
		*)
			die "Unknown command: ${cmd}"
			;;
	esac
}

main "$@"
