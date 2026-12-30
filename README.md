# Meowdows_sm8650AB_USB

SM8650-AB USB host integration for Windows on ARM.

## Redmi K80 · zorn

The XHC0 fragment uses PNP0D10, UID 0x20 and non-coherent DMA. The platform must also provide matching 32-bit IORT translation resources for USB SID 0x40, CB4. `bash build.sh` compiles a temporary SSDT around the fragment to check ASL syntax.

The OTG and ADSP files are firmware integration fragments, not a complete UEFI image. The slot selector checks live EFI markers and GPT and stops on ambiguity. Set `MEOW_ARCH_GUID` to the local arch partition GUID initializer and `MEOW_ARCH_START` and `MEOW_ARCH_END` to its first and last LBA in your private build. No installation identifiers are committed.

## Overview

Windows uses its inbox xHCI driver. The board code describes ACPI resources, host setup and the ADSP handoff. No Microsoft USB binaries or Qualcomm DSP firmware are included.

### Build requirements

The host check uses Bash and ACPICA iasl. For integration, supply Project Mu, the device firmware interfaces and local board settings.

This repository distributes source only. The build does not sign, install or flash anything. Hardware testing and signing require a separate deployment environment.
