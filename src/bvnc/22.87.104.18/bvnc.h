/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 Thalles Campagnani */
/**
 * Per-BVNC configuration: PowerVR GE8320 (Rogue Series8XE/XEP, "Doma") on
 * the Redmi 9A (MT6765, BVNC ``22.87.104.18``).
 *
 * Everything that depends on the GPU core lives here, and nowhere else:
 *
 * - the BVNC and the ``.fw`` file name;
 * - the container's device information (``BVNC_FEAT_*``, ``BVNC_QUIRKS``,
 *   ``BVNC_ERNS``), which ``tools/mkfw.py`` reads from this file;
 * - the hardware values the firmware code uses.
 *
 * Sources: the vendor DDK 1.10ED5101882 hardware definition for this BVNC
 * (``rgxconfig_km_22.V.104.18.h`` for the feature set,
 * ``rgxcore_km_22.87.104.18.h`` for the errata/enhancements, used as a
 * hardware reference only under the clean-room waiver), the mainline Mesa
 * device-info of the sibling Series8XE part GE8300 (``22.54.30``) for the
 * resource fields the vendor config does not enumerate, and the GE8100
 * (``22.49.21.16``) baseline for the unit-initialisation register tables.
 * There is no ``docsClean`` for this core in this repository; values taken
 * from GE8300 or the GE8100 baseline are marked provisional and are to be
 * confirmed against the hardware.
 *
 * Selected by ``make BVNC=22.87.104.18``, which passes ``BVNC_HEADER``;
 * ``fw.h`` includes it.
 */
#ifndef BVNC_22_87_104_18_H
#define BVNC_22_87_104_18_H

/* ------------------------------------------------------------ identity */
#define BVNC_B          22
#define BVNC_V          87
#define BVNC_N          104
#define BVNC_C          18

/* ------------------------------------------- container device information */
/*
 * The mainline device-info enumeration (pvr_rogue_fwif_dev_info.h), as
 * encoded by tools/mkfw.py. Vendor features with no mainline counterpart
 * (SINGLE_BIF, SIMPLE_INTERNAL_PARAMETER_FORMAT_V1) cannot be encoded: the
 * parameter format is declared through SIMPLE_PARAMETER_FORMAT_VERSION=1.
 */
/**
 * Hardware quirks (BRNs) declared to the host, space-separated. The core
 * errata are 43276, 44871 and 63553 (``rgxcore_km_22.87.104.18.h``); only
 * 63553 exists in the mainline enumeration, the others have no bit to
 * encode and are handled by the sequences in seq.c or not at all.
 */
#define BVNC_QUIRKS     "63553"
/** Enhancements (ERNs) declared to the host: 36400 and 61389 have no mainline bit. */
#define BVNC_ERNS       "42606 57596"
/** value features */
/** Provisional: the GE8300 value (1024*4*4 dwords); confirm against the hardware. */
#define BVNC_FEAT_COMMON_STORE_SIZE_IN_DWORDS        16384
/** Provisional: follows NUM_ISP_IPP_PIPES as on the GE8100/BXE-2-32; confirm. */
#define BVNC_FEAT_ISP_MAX_TILES_IN_FLIGHT            7
/** Provisional: the GE8300 value; confirm against the hardware. */
#define BVNC_FEAT_MAX_PARTITIONS                     10
#define BVNC_FEAT_NUM_CLUSTERS                       1     /* vendor config */
#define BVNC_FEAT_NUM_ISP_IPP_PIPES                  7     /* vendor config */
#define BVNC_FEAT_NUM_OSIDS                          8     /* vendor GPU_VIRTUALISATION_NUM_OS */
#define BVNC_FEAT_NUM_RASTER_PIPES                   1     /* vendor config */
#define BVNC_FEAT_PHYS_BUS_WIDTH                     36    /* vendor config */
#define BVNC_FEAT_SIMPLE_PARAMETER_FORMAT_VERSION    1     /* vendor config */
#define BVNC_FEAT_SLC_BANKS                          1     /* vendor config */
#define BVNC_FEAT_SLC_CACHE_LINE_SIZE_BITS           512   /* vendor config */
/** The vendor SLC size: a 64 KiB SLC (RGX_FEATURE_SLC_SIZE_IN_BYTES). */
#define BVNC_FEAT_SLC_SIZE_IN_KILOBYTES              64
#define BVNC_FEAT_TILE_SIZE_X                        16    /* GE8300 */
#define BVNC_FEAT_TILE_SIZE_Y                        16    /* GE8300 */
#define BVNC_FEAT_USC_MIN_OUTPUT_REGISTERS_PER_PIX   2     /* GE8300 */
#define BVNC_FEAT_VIRTUAL_ADDRESS_SPACE_BITS         40    /* vendor config */
#define BVNC_FEAT_ISP_SAMPLES_PER_PIXEL              1     /* GE8300 */
/* boolean features (vendor config rgxconfig_km_22.V.104.18.h) */
#define BVNC_FEAT_AXI_ACELITE                        1
#define BVNC_FEAT_COMPUTE                            1
#define BVNC_FEAT_GPU_VIRTUALISATION                 1
#define BVNC_FEAT_GS_RTA_SUPPORT                     1
#define BVNC_FEAT_MIPS                               1
#define BVNC_FEAT_PBE2_IN_XE                         1
#define BVNC_FEAT_PBVNC_COREID_REG                   1
#define BVNC_FEAT_PERFBUS                            1
#define BVNC_FEAT_ROGUEXE                            1
#define BVNC_FEAT_SIMPLE_INTERNAL_PARAMETER_FORMAT   1
#define BVNC_FEAT_SYS_BUS_SECURE_RESET               1

/* ------------------------------------------------- unit initialisation */
/**
 * SLC bypass bits, ORed into SLC_CTRL_BYPASS (0x3828) and its upper word.
 *
 * Provisional: the GE8100 baseline (``0x03008000``). That value bypasses
 * IPF_OBJ and IPF_CPF (SLCSIZE8/BRN61450) and, for an SLC below 128 KiB,
 * the TPU. This core has a 64 KiB SLC (also below 128 KiB, so the TPU
 * bypass still applies) but neither SLCSIZE8 nor BRN61450, so the exact
 * bypass set must be confirmed against the GE8320 vendor firmware / the
 * hardware; the extra IPF bypasses are functionally harmless if not needed.
 * This core has no big-SLC (XE) bypass extension, so the upper word is clear.
 */
#define BVNC_SLC_BYPASS_LO_SET   0x03008000u
/**
 * The MIPS wrapper does not decode the +2 MiB XPU broadcast bank (GE8100
 * baseline: broadcast writes there were silently dropped), so broadcast
 * writes go to the core 0 bank directly. Confirm for this wrapper.
 */
#define BVNC_NO_BCAST_BANK       1
/** Bit ORed into the upper word of SLC_CTRL_BYPASS (0x382C). */
#define BVNC_SLC_BYPASS_HI_SET   0x0000u

/**
 * Unit defaults before the init-done polls, as { register, value }
 * (broadcast writes, in this order).
 *
 * Provisional: the GE8100 (22.49.21.16) baseline. These are the Series8XE
 * unit-init registers; the GE8320 values must be confirmed against its
 * vendor firmware and the hardware (in particular the USC/PDS over-allocation
 * registers 0x4050/0x06D8, which the GE8100 port itself kept pending).
 */
#define BVNC_UNIT_DEFAULTS_1 \
	{ 0x0600, 0x44443B00 }, { 0x0604, 0 }, \
	{ 0x06D0, 31 }, \
	{ 0x4050, 0x2000 }, \
	{ 0x06D8, 0 }, \
	{ 0x0720, 0x0000000F }, \
	{ 0x0640, 7 }, { 0x0698, 9 }, { 0x0630, 1 }, { 0x0658, 7 }, \
	{ 0x06C0, 9 }, { 0x0648, 1 }, { 0x0608, 1 }

/**
 * Unit defaults after the init-done polls (broadcast writes).
 *
 * Provisional: the GE8100 (22.49.21.16) baseline; confirm for the GE8320.
 */
#define BVNC_UNIT_DEFAULTS_2 \
	{ 0x0700, 1 }, { 0x0358, 11 }, \
	{ 0x20F8, 1 }, { 0x2010, 0 }, { 0x2100, 0 }, \
	{ 0x13F8, 7 }, { 0x1500, 0x80 }, \
	{ 0x06B0, 0 }, { 0x1780, 0x21 }, { 0x1788, 0x20 }, { 0x178C, 0x20 }

/** TQ_3D clears CR[0x0700] and CR[0x0FA0] (vendor rgxfw_3d_kicktq). */
#define BVNC_TQ_CLEAR_0700      1

/*
 * MIPS TLB layout, used by boot.S and vectors.S (this directory). The same
 * layout as the GE8100/BXE-2-32 Series8XE: entry 2 is the register bank and
 * entry 4 the XPU broadcast bank, so Wired = TLB_NUM_WIRED + 1 once both are
 * written. Both 1 MiB page pairs are mapped at their physical address, taken
 * from ``reg_base`` in the boot data (the host configures the wrapper with
 * that physical base on the 32-bit bus). The broadcast bank is not decoded
 * by this wrapper, so writes use the core 0 bank directly
 * (``BVNC_NO_BCAST_BANK``).
 */
/** Wired TLB entry: page-table pages 0 and 1. */
#define TLB_WIRED_PT0       0
/** Wired TLB entry: page-table pages 2 and 3. */
#define TLB_WIRED_PT1       1
/** Wired TLB entry: register bank. */
#define TLB_WIRED_REGS      2
/** Wired TLB entry: stack. */
#define TLB_WIRED_STACK     3
/** Number of fixed wired entries; the broadcast bank takes the next one. */
#define TLB_NUM_WIRED       4
/** TLB size. */
#define TLB_NUM_ENTRIES     16

#endif