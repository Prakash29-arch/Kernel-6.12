/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ACPM_H__
#define __ACPM_H__

#include <linux/device.h>
#include <linux/types.h>

struct acpm_framework;

struct acpm_info {
	struct device *dev;
	void __iomem *timer_base;
	unsigned int timer_cnt;
	unsigned int enter_wfi;
};

#define EXYNOS_TIMER_APM_TCVR			(0x0008)
#define EXYNOS_PERI_TIMER_MAX			(0xFFFF)

/* Copy of the framework's header in SRAM, taken once at probe */
extern struct acpm_framework *acpm_initdata;
extern void __iomem *acpm_srambase;
extern bool acpm_sram_range_ok(u32 offset, u32 size);
extern bool exynos_acpm_timer_ready(void);
extern void exynos_acpm_timer_clear(void);
extern u32 exynos_get_peri_timer_icvra(void);
extern void __iomem *get_fvmap_base(void);

#endif
