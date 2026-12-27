/* SPDX-License-Identifier: GPL-2.0-only */
/*
 * Samsung debugging features for Samsung's SoC's.
 *
 * Copyright (c) 2024 Samsung Electronics Co., Ltd.
 *      http://www.samsung.com
 *
 * A13: the A13's own sec_debug (drivers/samsung/debug) is used, so the
 * built-in part has to agree with it. The table of member offsets above all:
 * the A13 bootloader reads the 5.10 layout.
 */

#ifndef SEC_DEBUG_BUILT_H
#define SEC_DEBUG_BUILT_H

#include <linux/sec_debug.h>

#ifdef CONFIG_SEC_DEBUG_AUTO_COMMENT
#define pr_auto_on(__pr_auto_cond, lvl, fmt, ...)	\
({							\
	if (__pr_auto_cond)				\
		pr_auto(lvl, fmt, ##__VA_ARGS__);	\
	else						\
		pr_emerg(fmt, ##__VA_ARGS__);		\
})
#else
#define pr_auto_on(__pr_auto_cond, lvl, fmt, ...)	pr_emerg(fmt, ##__VA_ARGS__)
#endif

#endif /* SEC_DEBUG_BUILT_H */
