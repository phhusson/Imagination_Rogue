<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (C) 2026 Pierre-Hugues Husson -->

# Patches: PowerVR GE8100 (BVNC 22.49.21.16) on Linux v7.4-rc4

Two driver-side changes needed by the free firmware for the K-Touch i9's
PowerVR GE8100 (Rogue Series8XE, BVNC `22.49.21.16`) on top of the
`patchs-enable-k1-bxe_2_32` and `patchs-enable-k3-bxm_4_64` series:

| Folder | Commits | Purpose |
|---|---|---|
| [01-pvr-ge8100](01-pvr-ge8100/README.md) | 4 | List GE8100 as experimental (with its firmware file), support MIPS firmware on a 32-bit physical bus, accept simple parameter format version 1, use a 1x1 macrotile for parameter format v1 |

## Apply

`../apply-patchs.py` applies the folder after the K1 and K3 patches, which
the new patches build on (their `case` lines share the experimental group).

## Firmware

The driver requests `powervr/rogue_22.49.21.16_v1.fw`, built by this
repository with `make BVNC=22.49.21.16`. The kernel does not verify the
firmware signature. Boot with `powervr.exp_hw_support=1` (or
`modprobe powervr exp_hw_support=1`) because the core is listed as
experimental.
