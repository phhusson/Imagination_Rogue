// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Thalles Campagnani
/**
 * Hardware sequences of the GE8320 (``22.87.104.18``, Redmi 9A / MT6765):
 * the functions of ``bvnc_seq.h``, plus :c:func:`dust_power`.
 *
 * There is no ``docsClean`` for this core in this repository: the sequences
 * are the Series8XE baseline adapted from the GE8100 (``22.49.21.16``) port,
 * with the per-core values from the vendor DDK 1.10ED5101882 hardware
 * reference (clean-room waiver) in ``bvnc.h``. The unit-initialisation
 * tables and the SLC bypass are the GE8100 baseline, pending confirmation
 * against the GE8320 hardware. This core's MIPS wrapper/driver details that
 * differ from the Rogue XE siblings are described in ``bvnc.h`` and
 * ``boot.S``: direct TLB PFN mapping without wrapper range remaps, no
 * broadcast bank, and the vendor unit-initialisation sequence.
 */
/**/
#include "kick.h"
#include "pm.h"
#include "bvnc_seq.h"

/* Recovery quiesce (hardware-recovery.md). */
#define CR_BIF_STALL            0x1340
#define CR_BIF_PENDING_A        0x1350
#define CR_BIF_PENDING_B        0x1338
#define CR_SLC_IDLE_A           0x03C8
#define CR_SLC_IDLE_B           0x3898
#define CR_TPU_FLUSH            0x1608

/** TPU filter/truncation mode (boot-gpu-init.md step 9). */
#define CR_TPU_FILTER_MODE      0x17B8
/** Multicore compute control (``MULTICORE_COMPUTE_CTRL_COMMON``). */
#define CR_MULTICORE_COMPUTE_CTRL 0xF330
/** ``ISP_RENDER`` (public). */
#define CR_ISP_RENDER           0x0F08
/** Pixel-pipe launch (no public name). */
#define CR_PIXEL_LAUNCH         0x0F00
/** PM trigger of the first geometry kick (no public name, E043). */
#define CR_TA_CACHE_INIT_FIRST  0x0258

/** ``CR_SOFT_RESET`` low word, first stage of the HWR reset: every GPU unit except the MIPS and MTS wrapper. */
#define SOFT_RESET_HWR_LO       0x13FFFC1Du
/** ``CR_SOFT_RESET`` high word, first stage. */
#define SOFT_RESET_HWR_HI       0xFFEFFE00u
/** Low-word bits added in the second stage. */
#define SOFT_RESET_HWR_LO2      0x10610000u
/** High-word bits added in the second stage. */
#define SOFT_RESET_HWR_HI2      0x00080004u

/*
 * Per-job cache flush on completion, before the command is retired
 * (kick-compute-and-3d.md, "Completion: per-job cache flush", answer to Q14).
 * None of these registers has a public name except MCU_FENCE and the SLC.
 */
#define CR_FLUSH_FE     0x4000
#define CR_FLUSH_USC    0x0688
#define CR_FLUSH_PDS    0x0668
#define CR_FLUSH_TPU    0x1608
#define CR_FLUSH_1480   0x1480
#define CR_FLUSH_1488   0x1488
#define CR_MCU_FENCE    0x1740
#define CR_FLUSH_1720   0x1720
#define CR_FLUSH_1728   0x1728

/**
 * Request a dust power-island transition.
 *
 * Powering up first marks the dusts active. The request is written, then
 * the firmware waits (10 ms at most) for ``POWER_COMPLETE``.
 *
 * Args:
 *     on: Power the dusts up (``true``) or down.
 *
 * Returns:
 *     ``true`` when the transition completed without ``POWER_ABORT``.
 */
bool dust_power(bool on)
{
	uint32_t req = on ? 1u : 0u;
	uint32_t n = gpu_num_dusts();
	bool ok;

	if (on)
		bcast_write32(CR_ACTIVE_DUSTS, (1u << n) - 1);
	cr_write32(CR_XPU_BROADCAST, 1);
	cr_write32(CR_EVENT_CLEAR, EV_POWER_COMPLETE | EV_POWER_ABORT);
	cr_write32(CR_POWER_REQ, req);
	cr_write32(CR_POWER_REQ, req | 2);
	ok = cr_poll32(CR_EVENT_STATUS, EV_POWER_COMPLETE, EV_POWER_COMPLETE, 10000);
	if (cr_read32(CR_EVENT_STATUS) & EV_POWER_ABORT)
		ok = false;
	cr_write32(CR_EVENT_CLEAR, EV_POWER_COMPLETE | EV_POWER_ABORT);
	cr_write32(CR_XPU_BROADCAST, 1);
	TRACE(SFID_POW_7, req, ok ? (1u << n) - 1 : 0);
	return ok;
}

/**
 * Initialise the GPU units after power-on, following the vendor firmware
 * sequence for this core.
 *
 * Forces the clocks on, flushes/invalidates the SLC and BIF MMU, sets the
 * SLC bypass (this core's SLC size), pulses the unit reset, sets the PDS
 * and USC execution bases, writes the pre-poll unit defaults, runs the
 * init-done handshakes, then writes the post-poll unit defaults, TPU
 * filter mode and TA/PM registers.
 *
 * Args:
 *     si: The host's ``sysinit``.
 *
 * Returns:
 *     ``true`` when both init-done polls completed.
 */
bool bvnc_units_init(struct sysinit *si)
{
	bool ok = true;

	/*
	 * Force the clocks on as the vendor firmware does at power-on
	 * (CLK_CTRL = 0x15155555, +4 = 0x55555500, CR[0xD200] = 0x511).
	 */
	bcast_write32(0x0000, 0x15155555);
	bcast_write32(0x0004, 0x55555500);
	bcast_write32(0xD200, 0x00000511);

	/* MMU/SLC flush before the unit setup (vendor rgxfw_caches_mmu_flushinval). */
	slc_flush_inval();
	bif_inval(0x1C);

	/* 3. SLC bypass (per BVNC: the SLC size) */
	bcast_write32(CR_SLC_CTRL_BYPASS, cr_read32(CR_SLC_CTRL_BYPASS) | BVNC_SLC_BYPASS_LO_SET);
	bcast_write32(CR_SLC_CTRL_BYPASS + 4, cr_read32(CR_SLC_CTRL_BYPASS + 4) | BVNC_SLC_BYPASS_HI_SET);

	/* 4. reset pulse */
	bcast_write32(CR_UNIT_RESET_PULSE, 1);
	bcast_write32(CR_UNIT_RESET_PULSE, 0);

	/* 5. PDS / USC execution bases */
#ifdef EXP_NO_PDS_BASE
	bcast_write64(CR_PDS_EXEC_BASE, 0);     /* E025: reproduce the E006 page fault */
#else
	bcast_write64(CR_PDS_EXEC_BASE, si->pds_exec_base);
#endif
	bcast_write64(CR_USC_EXEC_BASE0, si->usc_exec_base);
	bcast_write64(CR_USC_EXEC_BASE1, si->usc_exec_base);
	bcast_write64(CR_USC_EXEC_BASE2, si->usc_exec_base);

	/* 6. unit defaults, part 1: before the init-done polls (per BVNC) */
	static const struct { uint16_t off; uint32_t val; } defaults1[] = { BVNC_UNIT_DEFAULTS_1 };
	for (uint32_t i = 0; i < sizeof(defaults1) / sizeof(defaults1[0]); i++)
		bcast_write32(defaults1[i].off, defaults1[i].val);

	/* 7. init-done handshakes */
	bcast_write32(CR_INIT_DONE_A, 1);
	if (!cr_poll32(CR_INIT_DONE_A, 1, 0, 10000))
		ok = false;
	bcast_write32(CR_INIT_DONE_B, 1);
	bcast_write32(CR_INIT_DONE_C, 1);
	bcast_write32(CR_INIT_DONE_D, 1);
	if (!cr_poll32(CR_INIT_DONE_D, 1, 0, 10000))
		ok = false;

	/* 8. unit defaults, part 2: after the init-done polls (per BVNC) */
	static const struct { uint16_t off; uint32_t val; } defaults2[] = { BVNC_UNIT_DEFAULTS_2 };
	for (uint32_t i = 0; i < sizeof(defaults2) / sizeof(defaults2[0]); i++)
		bcast_write32(defaults2[i].off, defaults2[i].val);

	/*
	 * 9. TPU filter mode: BXE/Vulkan requires mode 8 (or 4 when only
	 * filter_flags bit 3 is set) even when mainline sysinit leaves
	 * filter_flags == 0, plus bit 1 and the TA perf / PM pause writes.
	 */
	{
		uint32_t f = si->filter_flags;
		uint32_t mode = (!(f & 0x4) && (f & 0x8)) ? 4 : 8;
		uint64_t perf = cr_read64(0x7610);

		bcast_write32(CR_TPU_FILTER_MODE, mode | 2u);
		bcast_write64(0x7610, perf | 0x8000);
		bcast_write32(0x02A0, 4);
	}

	/* 10. per-core index registers: single core (core 0 -> 0), reset value */

	return ok;
}

/**
 * Reset part of a recovery (``hardware-recovery.md``, answer to Q29b item
 * 4): stall the BIF and wait for it and the SLC to drain, invalidate the MMU
 * caches, disable partial renders, two-stage soft reset (every unit except
 * the MIPS and MTS wrapper, then the second-stage bits, 10 us, release),
 * re-initialise the units, unstall the BIF, TPU clean-up, SLC flush.
 *
 * Returns:
 *     ``true``: a failed poll is traced and the recovery goes on.
 */
bool bvnc_hwr_reset(void)
{
	/*
	 * 2. quiesce BIF/MMU/SLC (hardware-recovery.md "Detailed bus quiesce",
	 * answer to Q29b item 4): stall requests, wait for the BIF and the SLC
	 * to drain, invalidate the MMU caches.
	 */
	cr_write32(CR_BIF_STALL, cr_read32(CR_BIF_STALL) | 1);
	if (!cr_poll32(CR_BIF_PENDING_A, 0xFF, 0, 10000) ||
	    !cr_poll32(CR_BIF_PENDING_B, 0xFFFF, 0, 10000))
		TRACE(SFID_DBG_2, 0xE0431340u);
	cr_write32(CR_BIF_CTRL_INVAL, 0x1C);
	write_barrier();
	if (!cr_poll32(CR_SLC_IDLE_A, 0x20, 0x20, 10000) ||
	    !cr_poll32(CR_SLC_IDLE_B, 0xFF, 0xFF, 10000))
		TRACE(SFID_DBG_2, 0xE04303C8u);

	/* 3. disable partial renders */
	cr_write32(CR_PM_PARTIAL_RENDER_ENABLE, 0);

	/* 4. two-stage soft reset of the GPU units (not the MIPS / MTS wrapper) */
	bcast_write32(CR_SOFT_RESET, SOFT_RESET_HWR_LO);
	bcast_write32(CR_SOFT_RESET + 4, SOFT_RESET_HWR_HI);
	write_barrier();
	bcast_write32(CR_SOFT_RESET, SOFT_RESET_HWR_LO | SOFT_RESET_HWR_LO2);
	bcast_write32(CR_SOFT_RESET + 4, SOFT_RESET_HWR_HI | SOFT_RESET_HWR_HI2);
	(void)cr_read32(CR_SOFT_RESET);
	udelay(10);
	bcast_write32(CR_SOFT_RESET, 0);
	bcast_write32(CR_SOFT_RESET + 4, 0);
	(void)cr_read32(CR_SOFT_RESET);
	TRACE(SFID_MAIN_27);

	/* 5. re-initialise the units, unstall the BIF, TPU and SLC clean-up, BIF catalogue */
	gpu_power_on();
	gpu_units_init();
	cr_write32(CR_BIF_STALL, cr_read32(CR_BIF_STALL) & ~1u);
	bcast_write32(CR_TPU_FLUSH, 0x78001);
	cr_poll32(CR_TPU_FLUSH, 1, 0, 10000);
	slc_flush_inval();
	return true;
}

/** No register-override list on this core (``REGCONFIG`` is not sent by mainline). */
void bvnc_reg_cfg_apply(void)
{
}

/**
 * ``MMUCACHE`` (E015): flush and invalidate the SLC first, so that the MMU
 * does not walk stale lines, then the MMU caches, then the PM TLB.
 *
 * Args:
 *     bif_bits: ``CR_BIF_CTRL_INVAL`` bits.
 *     pm_tlb: Also invalidate the PM TLB.
 *
 * Returns:
 *     ``true``: failed polls are only traced.
 */
bool bvnc_mmu_cache_inval(uint32_t bif_bits, bool pm_tlb)
{
	if (bif_bits || pm_tlb)
		slc_flush_inval();
	bif_inval(bif_bits);
	if (pm_tlb)
		cr_write32(CR_PM_TLB_INVAL, 1);
	return true;
}

/**
 * Tasks are admitted one at a time on this core (single data master at a
 * time): a task starts only when no other data master is busy.
 *
 * Returns:
 *     ``true`` when every other data master is idle.
 */
bool bvnc_kick_admit(uint32_t dm, const struct fwcommoncontext *ctx, uint32_t cmd_id,
		     const void *payload)
{
	(void)ctx;
	(void)cmd_id;
	(void)payload;
	for (uint32_t d = 0; d < DM_MAX; d++) {
		if (d != dm && dms[d].busy)
			return false;
	}
	return true;
}

/**
 * Nothing: the BXE-2-32 specification gives no handling for ``GPIO_REQ`` or
 * ``USC_TRIGGER`` (routed to DM0, never seen on the K1).
 *
 * Args:
 *     ev: The ``CR_EVENT_STATUS`` bits that were set.
 */
void bvnc_gp_events(uint32_t ev)
{
}

/** Nothing beyond the shared state teardown. */
void bvnc_pow_off(void)
{
}

/**
 * Per-job cache flush on completion, before the command is retired.
 *
 * Follows ``kick-compute-and-3d.md`` "Completion: per-job cache flush"
 * (answer to Q14; geometry values from Q19b): front end, USC, PDS and TPU
 * flushes, the MCU fence for the data master, then an SLC flush. Data
 * masters other than geometry, fragment and compute only flush the SLC.
 *
 * Args:
 *     dm: The data master that finished.
 */
void bvnc_dm_cache_flush(uint32_t dm)
{
	bool frag = dm == DM_FRAG;

	if (dm != DM_FRAG && dm != DM_CDM && dm != DM_GEOM) {
		slc_flush_inval();
		return;
	}
	static const struct {
		uint32_t usc, mcu_lo, mcu_hi, f1720, slc;
	} v[3] = {
		/* geometry (TA), fragment/transfer (3D), compute (CDM) per vendor fw */
		{ 1, 0xC0000000u, 0x065, 0x27, 2 },
		{ 2, 0xC0000000u, 0x165, 0x2B, 4 },
		{ 4, 0xC0000000u, 0x265, 0x33, 8 },
	};
	uint32_t i = dm == DM_GEOM ? 0 : frag ? 1 : 2;
	uint32_t tpu;

	bcast_write32(CR_FLUSH_FE, 1);
	bcast_write32(CR_FLUSH_USC, v[i].usc);
	cr_poll32(CR_FLUSH_USC, v[i].usc, 0, 10000);
	bcast_write64(CR_MCU_FENCE, ((uint64_t)v[i].mcu_hi << 32) | v[i].mcu_lo);
	bcast_write32(CR_FLUSH_1720, v[i].f1720);
	cr_poll32(CR_FLUSH_1728, 1, 0, 10000);

	/* Series8XE TPU tag cache invalidate: preserve filter mode 0xA while pulsing bit 0 */
	tpu = cr_read32(CR_TPU_FILTER_MODE) | 0xAu;
	bcast_write32(CR_TPU_FILTER_MODE, tpu | 1u);
	bcast_write32(CR_TPU_FILTER_MODE, tpu & ~1u);

	if (dm != DM_CDM)
		write_barrier();
	bcast_write32(CR_SLC_CTRL_FLUSH_INVAL, v[i].slc);
	cr_poll32(CR_SLC_STATUS0, SLC_STATUS_FLUSH_PENDING, 0, 10000);
}

/**
 * Start a TQ_3D: ``CR[0x0FA0] = 0``, ``CR[0x1500] = 0x80``,
 * ``ISP_RENDER``, then ``0x0F00 = 1`` as the last write.
 *
 * Args:
 *     isp_render: The ``ISP_RENDER`` value (without the resume bit).
 */
void bvnc_tq_launch(uint32_t isp_render)
{
	(void)isp_render;
	bcast_write32(0x1500, 0x80);
	bcast_write32(0x0388, 0);
	bcast_write32(CR_PIXEL_LAUNCH, 1);      /* last write */
}

/**
 * ``MULTICORE_COMPUTE_CTRL_COMMON = (execute_count << 8) | 1`` (one core)
 * and the vendor compute-kick enable ``CR[0x0708] = 1``.
 *
 * Args:
 *     cmd: The compute command.
 */
void bvnc_cdm_multicore_ctrl(const struct cmd_compute *cmd)
{
	bcast_write32(0x0708, 1);
	(void)cr_read32(CR_MULTICORE_SYSTEM);
	bcast_write32(CR_MULTICORE_COMPUTE_CTRL, (cmd->execute_count << 8) | 1);
}

/** End-of-render sync: poll CR[0x1040] & 0x1f == 0x1f (vendor rgxfw_3d_hwevent). */
void bvnc_frag_end_sync(uint32_t ev)
{
	(void)ev;
	if (!cr_poll32(0x1040, 0x1Fu, 0x1Fu, 10000))
		TRACE(SFID_DBG_2, 0xE0431040u);
}

/** First geometry kick: PM trigger ``0x0258`` and its poll (E043). */
void bvnc_geom_first_kick_pm(void)
{
	cr_write32(CR_TA_CACHE_INIT_FIRST, 1);
	if (!cr_poll32(CR_TA_CACHE_INIT_FIRST, 1, 0, 10000))
		TRACE(SFID_DBG_2, 0xE0430258u);
}

/* Single core: the unicast bank is the only one. */
void bvnc_bif_cat_base(uint32_t slot, uint64_t pc)
{
	cr_write64(CR_BIF_CAT_BASE0 + 8 * slot, pc);
}

void bvnc_bif_cat_index(uint32_t dm, uint32_t shift, uint32_t slot)
{
	uint32_t lo = cr_read32(CR_BIF_CAT_BASE_INDEX);

	cr_write32(CR_BIF_CAT_BASE_INDEX, (lo & ~(7u << shift)) | (slot << shift));
	if (dm == DM_FRAG) {
		uint32_t b0 = cr_read32(0x1318);
		uint32_t b1 = cr_read32(0x131C);
		uint32_t v = (slot & 7u);
		b1 = (b1 & 0xF8F8F8F8u) | v | (v << 8) | (v << 16) | (v << 24);
		cr_write32(0x1318, b0);
		cr_write32(0x131C, b1);
	}
}
