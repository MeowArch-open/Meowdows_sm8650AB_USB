#!/bin/bash
set -eu
cd "$(dirname "$0")"
k=${WDK_ROOT:-/tmp/zwdk/c}
i=$k/Include/10.0.26100.0
l=$k/Lib/10.0.26100.0/km/ARM64
python overlay15.py "$k" >overlay.json
clang-cl /clang:-Wno-invalid-token-paste /clang:-ivfsoverlay /clang:overlay.json /clang:-Wno-nonportable-include-path --target=aarch64-pc-windows-msvc /c /O2 /Zl /kernel /W3 /D_ARM64_ /DARM64 /D_KERNEL_MODE /DNTDDI_VERSION=0x0A00000C /D_WIN32_WINNT=0x0A00 /DKMDF_VERSION_MAJOR=1 /DKMDF_VERSION_MINOR=15 /I"$i/km" /I"$i/shared" /I"$i/km/crt" /I"$k/Include/wdf/kmdf/1.15" zdma.c entry.c
lld-link /tsaware:no /driver:wdm /base:0x180000000 /filealign:4096 /release /subsystem:native,10.00 /machine:arm64 /entry:ZornEntry /nodefaultlib /out:zdma.sys zdma.obj entry.obj /libpath:"$l" /libpath:"$k/Lib/wdf/kmdf/ARM64/1.15" wdfdriverentry.lib wdfldr.lib ntoskrnl.lib vhfkm.lib libcntpr.lib hal.lib bufferoverflowfastfailk.lib
