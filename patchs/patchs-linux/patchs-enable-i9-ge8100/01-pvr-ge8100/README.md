<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (C) 2026 Pierre-Hugues Husson -->

# 01 - drm/imagination: GE8100 support

1. `drm/imagination: Add GE8100 (22.49.21.16) as experimental` lists the
   BVNC in `pvr_gpu_support_level()` and declares the firmware file.
2. `drm/imagination: Support MIPS firmware on a 32-bit physical bus` accepts
   a `phys_bus_width` of 32 (or less), programs the MIPS wrapper with the
   physical register base in that case (as the vendor driver does, and as
   the firmware's TLB setup expects), and only applies the 63553 remap-5
   workaround where it is meaningful (36-bit-capable cores, or a 32-bit core
   whose register base is 0).
3. `drm/imagination: Accept simple parameter format version 1` accepts the
   GE8100's format version (same macrotile layout in the kernel; Mesa uses
   the version for region-header grouping) instead of warning on it.

Tested on a K-Touch i9 (MT6739): mainline `powervr` boots the firmware and
Mesa Vulkan compute and copy jobs pass.
