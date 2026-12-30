# Meowdows_sm8650AB_USB

SM8650-AB USB host integration and Windows keyboard diagnostics.

## Redmi K80 · zorn

The XHC0 fragment uses PNP0D10, UID 0x20 and non-coherent DMA. The platform must also provide matching 32-bit IORT translation resources for USB SID 0x40, CB4. `bash build.sh` compiles a temporary SSDT around the fragment to check ASL syntax. Add `--diagnostic` to build the earlier direct keyboard probe in `dma32/keyboard`. This probe is for debugging, and should never own the same controller as the production xHCI driver.

The OTG and ADSP files are firmware integration fragments, not a complete UEFI image. The slot selector checks live EFI markers and GPT and stops on ambiguity. Set `MEOW_ARCH_GUID` to the local arch partition GUID initializer and `MEOW_ARCH_START` and `MEOW_ARCH_END` to its first and last LBA in your private build. No installation identifiers are committed.

## Overview

Windows uses its inbox xHCI driver. The board code describes ACPI resources, host setup and the ADSP handoff. The device branch also contains the earlier keyboard diagnostic. No Microsoft USB binaries or Qualcomm DSP firmware are included.

### Windows cross-build

Use a case-sensitive Linux checkout, Bash, Python 3, Clang with clang-cl, LLD, llvm-dlltool and the Windows SDK/WDK 10.0.26100.0 ARM64. Point `WDK_ROOT` and `ZORN_WDK` at the kit directory containing Include and Lib. The scripts default to `/tmp/zwdk/c`. KMDF targets additionally use the 1.15 headers and ARM64 libraries. The helper applications use MinGW headers from `/usr/x86_64-w64-mingw32/include`. ASL checks require iasl.

This repository distributes source only. The build does not sign, install or flash anything. Hardware testing and signing require a separate deployment environment.
