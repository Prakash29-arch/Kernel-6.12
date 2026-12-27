/* SPDX-License-Identifier: GPL-2.0 */
/* SPDX-FileCopyrightText: The LineageOS Project */
/*
 * The *_flags() variants of the integer GPIO lookup that 5.10 has and 6.12
 * dropped. The A13's GPIO controllers use two cells: pin and flags.
 */
#ifndef __LINUX_OF_GPIO_LEGACY_H
#define __LINUX_OF_GPIO_LEGACY_H

#include <linux/gpio.h>
#include <linux/of.h>
#include <linux/of_gpio.h>

#define GPIOF_DIR_OUT	(0 << 0)
#define GPIOF_DIR_IN	(1 << 0)

enum of_gpio_flags {
	OF_GPIO_ACTIVE_LOW = 0x1,
	OF_GPIO_SINGLE_ENDED = 0x2,
	OF_GPIO_OPEN_DRAIN = 0x4,
	OF_GPIO_TRANSITORY = 0x8,
	OF_GPIO_PULL_UP = 0x10,
	OF_GPIO_PULL_DOWN = 0x20,
};

static inline int of_get_named_gpio_flags(const struct device_node *np,
					  const char *list_name, int index,
					  enum of_gpio_flags *flags)
{
	struct of_phandle_args args;
	int gpio = of_get_named_gpio(np, list_name, index);

	if (flags) {
		*flags = 0;
		if (gpio_is_valid(gpio) &&
		    !of_parse_phandle_with_args_map(np, list_name, "gpio",
						    index, &args)) {
			if (args.args_count > 1)
				*flags = args.args[1];
			of_node_put(args.np);
		}
	}

	return gpio;
}

static inline int of_get_gpio_flags(const struct device_node *np, int index,
				    enum of_gpio_flags *flags)
{
	return of_get_named_gpio_flags(np, "gpios", index, flags);
}

static inline int of_gpio_count(const struct device_node *np)
{
	return of_count_phandle_with_args(np, "gpios", "#gpio-cells");
}

static inline int of_get_gpio(const struct device_node *np, int index)
{
	return of_get_gpio_flags(np, index, NULL);
}

#endif
