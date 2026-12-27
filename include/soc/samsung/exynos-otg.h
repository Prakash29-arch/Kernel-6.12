/* SPDX-License-Identifier: GPL-2.0 */
/* SPDX-FileCopyrightText: The LineageOS Project */
/* USB state for the power drivers: 0 = off, 1 = connected, 2 = L2 suspend */
#ifndef __EXYNOS_OTG_H
#define __EXYNOS_OTG_H

#include <linux/types.h>

#if IS_ENABLED(CONFIG_USB_DWC3_EXYNOS3830)
extern u32 otg_is_connect(void);
#else
/* The mainline USB driver cannot tell: never cut the power under it */
static inline u32 otg_is_connect(void)
{
	return 1;
}
#endif

#endif
