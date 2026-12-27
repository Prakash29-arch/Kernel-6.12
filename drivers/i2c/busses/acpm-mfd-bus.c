// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Driver for Samsung ACPM MFD BUS
 *
 * Copyright (C) 2019 Samsung Electronics Ltd.
 *	Hyeonseong Gil <hs.gil@samsung.com>
 *
 * From the Galaxy A13's 5.10 kernel. The bus only gives the PMIC and codec
 * drivers their devices; register access goes through the power firmware, see
 * acpm_mfd.c. A plain I2C transfer is refused here: the 5.10 driver returned
 * success without doing anything, which a probing driver can take for a chip.
 */

#include <linux/i2c.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/slab.h>

static int exynos_acpm_mfd_bus_xfer(struct i2c_adapter *adap,
			  struct i2c_msg *msgs, int num)
{
	return -EOPNOTSUPP;
}

static u32 exynos_acpm_mfd_bus_func(struct i2c_adapter *adap)
{
	return I2C_FUNC_I2C;
}

static const struct i2c_algorithm exynos_acpm_mfd_bus_algorithm = {
	.master_xfer		= exynos_acpm_mfd_bus_xfer,
	.functionality		= exynos_acpm_mfd_bus_func,
};

static int exynos_acpm_mfd_bus_probe(struct platform_device *pdev)
{
	struct i2c_adapter *adap;
	int ret;

	adap = devm_kzalloc(&pdev->dev, sizeof(*adap), GFP_KERNEL);
	if (!adap)
		return -ENOMEM;

	strscpy(adap->name, "exynos-acpm-mfd-bus", sizeof(adap->name));
	adap->owner = THIS_MODULE;
	adap->algo = &exynos_acpm_mfd_bus_algorithm;
	adap->dev.of_node = pdev->dev.of_node;
	adap->dev.parent = &pdev->dev;

	ret = devm_i2c_add_adapter(&pdev->dev, adap);
	if (ret < 0)
		return dev_err_probe(&pdev->dev, ret, "failed to add bus to i2c core\n");

	dev_info(&pdev->dev, "acpm mfd bus driver probe was succeeded\n");

	return 0;
}

static const struct of_device_id exynos_acpm_mfd_bus_match[] = {
	{ .compatible = "samsung,exynos-acpm-mfd-bus" },
	{}
};
MODULE_DEVICE_TABLE(of, exynos_acpm_mfd_bus_match);

static struct platform_driver exynos_acpm_mfd_bus_driver = {
	.probe		= exynos_acpm_mfd_bus_probe,
	.driver		= {
		.name	= "exynos-acpm-mfd-bus",
		.of_match_table = exynos_acpm_mfd_bus_match,
		.suppress_bind_attrs = true,
	},
};

static int __init exynos_acpm_mfd_bus_init(void)
{
	return platform_driver_register(&exynos_acpm_mfd_bus_driver);
}
subsys_initcall(exynos_acpm_mfd_bus_init);

MODULE_DESCRIPTION("Exynos ACPM MFD bus driver");
MODULE_AUTHOR("Hyeonseong Gil, <hs.gil@samsung.com>");
MODULE_LICENSE("GPL v2");
