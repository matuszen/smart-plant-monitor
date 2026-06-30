#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
build_dir="${1:-${repo_root}/build}"

if [[ ! -f "${build_dir}/compile_commands.json" ]]; then
    echo "Missing compile database: ${build_dir}/compile_commands.json" >&2
    echo "Run CMake configure with CMAKE_EXPORT_COMPILE_COMMANDS=ON first." >&2
    exit 1
fi

if ! command -v clang-tidy >/dev/null 2>&1; then
    echo "clang-tidy is not available in PATH." >&2
    exit 127
fi

cd "${repo_root}"

mapfile -t files < <(
    find app config network sensors tests utils \
        -type f -name '*.cpp' \
        | sort
)

if ((${#files[@]} == 0)); then
    echo "No C++ source files found for clang-tidy."
    exit 0
fi

warnings_as_errors='bugprone-*,performance-*,portability-*,modernize-*,readability-*,cppcoreguidelines-*'
extra_args=(
    --extra-arg=-Wno-old-style-cast
    --extra-arg=-Wno-volatile
    --extra-arg=-Wno-unknown-warning-option
)

for file in "${files[@]}"; do
    echo "clang-tidy ${file}"
    clang-tidy \
        -p "${build_dir}" \
        --warnings-as-errors="${warnings_as_errors}" \
        "${extra_args[@]}" \
        "${file}"
done
