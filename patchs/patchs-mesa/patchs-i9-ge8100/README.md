<!-- SPDX-License-Identifier: GPL-3.0-or-later -->
<!-- Copyright (C) 2026 Pierre-Hugues Husson -->

# Mesa patches: PowerVR GE8100 (22.49.21.16)

| Folder | Patch | Purpose |
|---|---|---|
| `01-device-info` | `pvr: Add GE8100 (22.49.21.16) device info` | Recognise the i9's GE8100 (BVNC 22.49.21.16) in Mesa's device-info table |

The values match the firmware's container device info (`src/bvnc/22.49.21.16/bvnc.h`)
and the sibling GE8300 where this core's hardware configuration is not documented yet.
