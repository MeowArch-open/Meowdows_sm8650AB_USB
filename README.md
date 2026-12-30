# Meowdows_sm8650AB_USB

SM8650-AB USB host integration and Windows keyboard diagnostics.

**[Redmi K80 · zorn](https://github.com/MeowArch-open/Meowdows_sm8650AB_USB/tree/zorn)** · [All branches](https://github.com/MeowArch-open/Meowdows_sm8650AB_USB/branches)

Use `git switch zorn` after cloning to get the complete device checkout. The branch includes its shared sources.

## Overview

Windows uses its inbox xHCI driver. The board code describes ACPI resources, host setup and the ADSP handoff. The device branch also contains the earlier keyboard diagnostic. No Microsoft USB binaries or Qualcomm DSP firmware are included.

This repository distributes source only. The build does not sign, install or flash anything. Hardware testing and signing require a separate deployment environment.
