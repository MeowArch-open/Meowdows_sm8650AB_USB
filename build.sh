#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
umask 077
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
{
    echo 'DefinitionBlock ("", "SSDT", 2, "ZORN  ", "USBTEST ", 1) { Scope (\_SB) {'
    cat acpi/xhci.asl
    echo '} }'
} > "$tmp/check.asl"
iasl "$tmp/check.asl"
if [[ ${1:-} == --diagnostic ]]; then bash dma32/keyboard/build6.sh; fi
