#!/usr/bin/env bash
# Assemble a bundle with the shared modules and pass the remaining arguments to QXC.
set -euo pipefail

if [[ $# -lt 2 || ( $1 != check && $1 != build ) ]]; then
    echo "Usage: $0 check <bundle> [targets] | build <bundle> <output> [targets]" >&2
    exit 1
fi

command_name="$1"
bundle="$2"
shift 2
directory="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
mkdir -p "$directory/../tmp"
source="$(mktemp -d "$directory/../tmp/qxc-bundle.XXXXXXXX")"
trap 'rm -rf -- "$source"' EXIT

cp "$bundle/qxcbuild.yml" "$source/"
cp -R "$directory/tests/testdata/testbundle/modules" "$source/"
cp -R "$bundle"/modules/* "$source/modules/"
"${QXC:-qxc}" "$command_name" "$source" "$@"
