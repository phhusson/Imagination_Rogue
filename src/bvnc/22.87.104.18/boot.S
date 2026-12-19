/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Copyright (C) 2026 Thalles Campagnani */
/**
 * Reset / NMI entry (``0xBFC00000``, KSEG1, microMIPS).
 *
 * Brings the MIPS core to a state where C code can run from the mapped
 * firmware heap:
 *
 * - CP0 setup (exception base, vectored interrupts, uncached KSEG0);
 * - TLB cleared, then wired entries for the register bank, the host page
 *   table and the stack, all mapped by direct physical PFN (this core's
 *   wrapper has no usable range remap; the host configures the wrapper
 *   with the GPU's physical register base on its 32-bit bus);
 * - ``.bss`` cleared, stack pointer set, jump to ``fw_main()`` through
 *   ``ERET``.
 *
 * This is also the warm-boot path: every boot re-initialises everything.
 */
#include "layout.h"
#include "regs.h"
#include BVNC_HEADER

	.set	micromips
	.set	noreorder
	.set	noat

/**
 * Write a progress marker to the boot-stage word of the boot-data page.
 *
 * The page is reached through KSEG1, so this works before the TLB is set up.
 * Expects ``$25`` to hold the boot-data address; clobbers ``$26``.
 *
 * Args:
 *     v: The marker (``0xA0nn`` during CP0 setup, ``0xB007n`` afterwards).
 */
	.macro	MARK v
	li	$26, \v
	sw	$26, BD_BOOT_STAGE($25)
	.endm

	.section .boot, "ax"
/**
 * Reset entry point, at ``0xBFC00000``.
 *
 * - Sets ``Status`` (CU0, BEV, ERL; interrupts off), makes KSEG0 uncached
 *   (the firmware never uses the caches), makes exception handlers
 *   microMIPS, selects dedicated interrupt vectors 256 bytes apart and sets
 *   ``EBase`` to the exception page.
 * - Invalidates every TLB entry, then wires the register bank and the XPU
 *   broadcast bank (1 MiB pages at their physical address; the wrapper
 *   does not decode the broadcast bank on this core, see ``bvnc.h``), the
 *   four host page-table pages and the two stack pages, all by direct
 *   physical PFN in the TLB entries (this core's wrapper has no usable
 *   range remap on mainline).
 * - Sets ``Wired``, the next dynamic TLB slot and the stack pointer, then
 *   leaves reset mode with ``ERET`` to :c:func:`fw_entry`.
 *
 * Progress is written to the boot-stage word and ``CR_DBG_STAGE``.
 */
	.globl	_reset
	.ent	_reset
_reset:
	li	$25, FW_BOOT_DATA_VA
	MARK	0xA001
	/* Status: CU0 | BEV | ERL, interrupts off */
	li	$26, 0x10400004
	mtc0	$26, $12, 0
	ehb

	MARK	0xA002
	/* Config.K0 = 2 (uncached): caches are never used by this firmware */
	mfc0	$26, $16, 0
	li	$27, ~7
	and	$26, $26, $27
	ori	$26, $26, 2
	mtc0	$26, $16, 0

	MARK	0xA003
	/* Config3.ISAOnExc = 1: exception handlers are microMIPS */
	mfc0	$26, $16, 3
	lui	$27, 0x0001
	or	$26, $26, $27
	mtc0	$26, $16, 3

	MARK	0xA004
	/* Cause.IV = 1 (dedicated interrupt vectors) */
	lui	$26, 0x0080
	mtc0	$26, $13, 0

	MARK	0xA005
	/* EBase */
	li	$26, FW_EXC_VA
	mtc0	$26, $15, 1

	MARK	0xA006
	/* IntCtl.VS = 256 bytes */
	mfc0	$26, $12, 1
	li	$27, ~(0x1F << 5)
	and	$26, $26, $27
	ori	$26, $26, (0x08 << 5)
	mtc0	$26, $12, 1

	mtc0	$0, $9, 0		/* Count */
	mtc0	$0, $5, 0		/* PageMask = 4 KiB */
	mtc0	$0, $6, 0		/* Wired = 0 */
	mtc0	$0, $2, 0
	mtc0	$0, $3, 0
	ehb

	MARK	0xA007
	/* Invalidate all TLB entries: unique KSEG0 VPNs, never matched */
	li	$8, 0
	li	$9, TLB_NUM_ENTRIES
	lui	$10, 0x8000
1:	mtc0	$8, $0, 0
	sll	$11, $8, 13
	or	$11, $11, $10
	mtc0	$11, $10, 0
	ehb
	tlbwi
	ehb
	addiu	$8, $8, 1
	bne	$8, $9, 1b
	nop

	MARK	0xA008
	/*
	 * Wired entries 2 and 4: register bank (core banks) and XPU broadcast
	 * bank, 1 MiB pages, uncached.  No remap needed: the wrapper decodes
	 * the register bank address itself. This core has a 32-bit physical
	 * bus, so the banks are mapped at their physical address
	 * (``reg_base`` in the boot data, offset 8) and the host configures
	 * the wrapper with that base, as the vendor driver does.
	 */
	lw	$24, 8($25)		/* reg_base low word */
	li	$26, 0x001FE000
	mtc0	$26, $5, 0		/* PageMask = 1 MiB */
	li	$8, TLB_WIRED_REGS
	mtc0	$8, $0, 0
	li	$26, FW_REGS_VA
	mtc0	$26, $10, 0
	srl	$26, $24, 6		/* PFN of reg_base, in EntryLo position */
	ori	$27, $26, (2 << 3) | 7
	mtc0	$27, $2, 0
	li	$27, 0x100000 >> 6	/* PFN step of the odd 1 MiB page */
	addu	$26, $26, $27
	ori	$26, $26, (2 << 3) | 7
	mtc0	$26, $3, 0
	ehb
	tlbwi
	ehb
	li	$8, TLB_NUM_WIRED	/* extra slot after the fixed ones: broadcast bank */
	mtc0	$8, $0, 0
	li	$26, FW_BCAST_VA
	mtc0	$26, $10, 0
	srl	$26, $24, 6
	li	$27, (FW_BCAST_VA - FW_REGS_VA) >> 6
	addu	$26, $26, $27
	ori	$27, $26, (2 << 3) | 7
	mtc0	$27, $2, 0
	li	$27, 0x100000 >> 6
	addu	$26, $26, $27
	ori	$26, $26, (2 << 3) | 7
	mtc0	$26, $3, 0
	ehb
	tlbwi
	ehb
	mtc0	$0, $5, 0		/* back to 4 KiB pages */
	ehb

	MARK	0xA009
	li	$1, FW_REGS_VA		/* $1 = register bank */
	li	$25, FW_BOOT_DATA_VA	/* $25 = boot data (uncached KSEG1) */
	li	$26, 0xB0071
	sw	$26, BD_BOOT_STAGE($25)
	sw	$26, CR_DBG_STAGE($1)

	/*
	 * Page table: 4 pages at 0xCF000000, TLB entries PT0/PT1. This core
	 * maps them at their physical address (direct PFN, no wrapper range
	 * remap), as the vendor firmware does.
	 */
	li	$8, 0			/* pair index: pages 2p, 2p+1 */
3:	mtc0	$8, $0, 0		/* Index = TLB_WIRED_PT0 + p (PT0 is entry 0) */
	sll	$11, $8, 13
	li	$24, FW_PT_VA
	addu	$11, $11, $24
	mtc0	$11, $10, 0		/* EntryHi */
	sll	$9, $8, 4		/* 16 bytes per pair in the boot data */
	addu	$9, $9, $25
	lw	$10, 16($9)		/* pt_phys_addr[2p] low (32-bit bus: high is 0) */
	srl	$10, $10, 6
	ori	$10, $10, (2 << 3) | 7
	mtc0	$10, $2, 0
	lw	$10, 24($9)		/* pt_phys_addr[2p+1] low */
	srl	$10, $10, 6
	ori	$10, $10, (2 << 3) | 7
	mtc0	$10, $3, 0
	ehb
	tlbwi
	ehb
	addiu	$8, $8, 1
	li	$9, 2
	bne	$8, $9, 3b
	nop

	li	$26, 0xB0072
	sw	$26, BD_BOOT_STAGE($25)
	sw	$26, CR_DBG_STAGE($1)

	/* Stack: 2 pages at 0xCF600000, direct PFN from the host PTEs */
	li	$9, FW_PT_VA + (((FW_STACK_HEAP_VA - FW_HEAP_BASE) >> 12) << 2)
	lw	$10, 0($9)		/* PTE of stack page 0 */
	lw	$11, 4($9)		/* PTE of stack page 1 */

	li	$8, TLB_WIRED_STACK
	mtc0	$8, $0, 0
	li	$9, FW_STACK_VA
	mtc0	$9, $10, 0
	li	$12, 0x03FFFFC0		/* 32-bit EntryLo PFN mask */
	and	$10, $10, $12
	ori	$10, $10, (2 << 3) | 7
	mtc0	$10, $2, 0
	and	$11, $11, $12
	ori	$11, $11, (2 << 3) | 7
	mtc0	$11, $3, 0
	ehb
	tlbwi
	ehb

	li	$8, TLB_NUM_WIRED + 1	/* fixed entries + broadcast bank */
	mtc0	$8, $6, 0			/* Wired */
	sw	$8, BD_TLB_NEXT($25)
	sw	$0, BD_IN_EXCEPTION($25)
	ehb

	li	$26, 0xB0073
	sw	$26, BD_BOOT_STAGE($25)
	sw	$26, CR_DBG_STAGE($1)

	li	$sp, FW_STACK_VA + FWL_STACK_SIZE - 16

	/* Leave reset mode: ERET to fw_entry with ERL cleared, BEV cleared */
	li	$26, 0x10000004		/* CU0 | ERL */
	mtc0	$26, $12, 0
	ehb
	la	$26, fw_entry
	ori	$26, $26, 1		/* microMIPS ISA bit */
	mtc0	$26, $30, 0		/* ErrorEPC */
	ehb
	eret
	nop
	.end	_reset
