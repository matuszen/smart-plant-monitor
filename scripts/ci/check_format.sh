#!/usr/bin/env bash
set -euo pipefail

repo_root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "${repo_root}"

mapfile -t files < <(
    find app config network sensors tests utils web \
        -type f \( -name '*.cpp' -o -name '*.hpp' -o -name '*.h' -o -name '*.c' \) \
        | sort
)

if ((${#files[@]} == 0)); then
    echo "No source files found for clang-format."
    exit 0
fi

clang-format --dry-run --Werror "${files[@]}"
