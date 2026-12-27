// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * s2mpu12-core.c - mfd core driver for the s2mpu12
 *
 * Copyright (C) 2022 Samsung Electronics
 *
 * From the Galaxy A13's 5.10 kernel. Differences for 6.12: only the register
 * path through the power firmware is kept (the A13 has no other), and the
 * error paths give back everything that probe took. It cannot be unbound.
 */

#include <linux/module.h>
#include <linux/slab.h>
#include <linux/i2c.h>
#include <linux/irq.h>
#include <linux/interrupt.h>
#include <linux/mutex.h>
#include <linux/mfd/core.h>
#include <linux/mfd/samsung/s2mpu12.h>
#include <linux/mfd/samsung/s2mpu12-regulator.h>
#include <linux/of.h>
#include <linux/rtc.h>
#include <soc/samsung/acpm_mfd.h>

#define I2C_ADDR_TOP	0x00
#define I2C_ADDR_PMIC	0x01
#define I2C_ADDR_RTC	0x02
#define I2C_ADDR_CLOSE	0x0F
#define S2MPU12_CHANNEL	(0)

static struct device_node *acpm_mfd_node;

static const struct mfd_cell s2mpu12_devs[] = {
	{ .name = "s2mpu12-regulator", },
	{ .name = "s2mpu12-rtc", },
#if IS_ENABLED(CONFIG_KEYBOARD_S2MPU12)
	{ .name = "s2mpu12-power-keys", },
#endif
};

int s2mpu12_read_reg(struct i2c_client *i2c, u8 reg, u8 *dest)
{
	int ret;

	ret = exynos_acpm_read_reg(acpm_mfd_node, S2MPU12_CHANNEL, i2c->addr, reg, dest);
	if (ret) {
		pr_err("[%s] acpm ipc fail!\n", __func__);
		return ret;
	}
	return 0;
}
EXPORT_SYMBOL_GPL(s2mpu12_read_reg);

int s2mpu12_bulk_read(struct i2c_client *i2c, u8 reg, int count, u8 *buf)
{
	int ret;

	ret = exynos_acpm_bulk_read(acpm_mfd_node, S2MPU12_CHANNEL, i2c->addr, reg, count, buf);
	if (ret) {
		pr_err("[%s] acpm ipc fail!\n", __func__);
		return ret;
	}
	return 0;
}
EXPORT_SYMBOL_GPL(s2mpu12_bulk_read);

int s2mpu12_write_reg(struct i2c_client *i2c, u8 reg, u8 value)
{
	int ret;

	ret = exynos_acpm_write_reg(acpm_mfd_node, S2MPU12_CHANNEL, i2c->addr, reg, value);
	if (ret) {
		pr_err("[%s] acpm ipc fail!\n", __func__);
		return ret;
	}
	return ret;
}
EXPORT_SYMBOL_GPL(s2mpu12_write_reg);

int s2mpu12_bulk_write(struct i2c_client *i2c, u8 reg, int count, u8 *buf)
{
	int ret;

	ret = exynos_acpm_bulk_write(acpm_mfd_node, S2MPU12_CHANNEL, i2c->addr, reg, count, buf);
	if (ret) {
		pr_err("[%s] acpm ipc fail!\n", __func__);
		return ret;
	}
	return ret;
}
EXPORT_SYMBOL_GPL(s2mpu12_bulk_write);

int s2mpu12_update_reg(struct i2c_client *i2c, u8 reg, u8 val, u8 mask)
{
	int ret;

	ret = exynos_acpm_update_reg(acpm_mfd_node, S2MPU12_CHANNEL, i2c->addr, reg, val, mask);
	if (ret) {
		pr_err("[%s] acpm ipc fail!\n", __func__);
		return ret;
	}
	return ret;
}
EXPORT_SYMBOL_GPL(s2mpu12_update_reg);

static int of_s2mpu12_dt(struct device *dev,
			 struct s2mpu12_platform_data *pdata,
			 struct s2mpu12_dev *s2mpu12)
{
	struct device_node *np = dev->of_node;
	int ret, strlen;
	const char *status;
	u32 val;

	if (!np)
		return -EINVAL;

	acpm_mfd_node = np;
	status = of_get_property(np, "s2mpu12,wakeup", &strlen);
	if (status == NULL)
		return -EINVAL;
	if (strlen > 0) {
		if (!strcmp(status, "enabled") || !strcmp(status, "okay"))
			pdata->wakeup = true;
		else
			pdata->wakeup = false;
	}

	/* WTSR, SMPL */
	pdata->wtsr_smpl = devm_kzalloc(dev, sizeof(*pdata->wtsr_smpl),
			GFP_KERNEL);
	if (!pdata->wtsr_smpl)
		return -ENOMEM;

	status = of_get_property(np, "wtsr_en", &strlen);
	if (status == NULL)
		return -EINVAL;
	if (strlen > 0) {
		if (!strcmp(status, "enabled") || !strcmp(status, "okay"))
			pdata->wtsr_smpl->wtsr_en = true;
		else
			pdata->wtsr_smpl->wtsr_en = false;
	}

	status = of_get_property(np, "smpl_en", &strlen);
	if (status == NULL)
		return -EINVAL;
	if (strlen > 0) {
		if (!strcmp(status, "enabled") || !strcmp(status, "okay"))
			pdata->wtsr_smpl->smpl_en = true;
		else
			pdata->wtsr_smpl->smpl_en = false;
	}

	ret = of_property_read_u32(np, "wtsr_timer_val",
			&pdata->wtsr_smpl->wtsr_timer_val);
	if (ret)
		return -EINVAL;

	ret = of_property_read_u32(np, "smpl_timer_val",
			&pdata->wtsr_smpl->smpl_timer_val);
	if (ret)
		return -EINVAL;

	ret = of_property_read_u32(np, "check_jigon", &val);
	if (ret)
		return -EINVAL;
	pdata->wtsr_smpl->check_jigon = !!val;

	/* init time */
	pdata->init_time = devm_kzalloc(dev, sizeof(*pdata->init_time),
			GFP_KERNEL);
	if (!pdata->init_time)
		return -ENOMEM;

	ret = of_property_read_u32(np, "init_time,sec",
			&pdata->init_time->tm_sec);
	if (ret)
		return -EINVAL;

	ret = of_property_read_u32(np, "init_time,min",
			&pdata->init_time->tm_min);
	if (ret)
		return -EINVAL;

	ret = of_property_read_u32(np, "init_time,hour",
			&pdata->init_time->tm_hour);
	if (ret)
		return -EINVAL;

	ret = of_property_read_u32(np, "init_time,mday",
			&pdata->init_time->tm_mday);
	if (ret)
		return -EINVAL;

	ret = of_property_read_u32(np, "init_time,mon",
			&pdata->init_time->tm_mon);
	if (ret)
		return -EINVAL;

	ret = of_property_read_u32(np, "init_time,year",
			&pdata->init_time->tm_year);
	if (ret)
		return -EINVAL;

	ret = of_property_read_u32(np, "init_time,wday",
			&pdata->init_time->tm_wday);
	if (ret)
		return -EINVAL;

	/* rtc optimize */
	ret = of_property_read_u32(np, "osc-bias-up", &val);
	if (!ret)
		pdata->osc_bias_up = val;
	else
		pdata->osc_bias_up = -1;

	ret = of_property_read_u32(np, "rtc_cap_sel", &val);
	if (!ret)
		pdata->cap_sel = val;
	else
		pdata->cap_sel = -1;

	ret = of_property_read_u32(np, "rtc_osc_xin", &val);
	if (!ret)
		pdata->osc_xin = val;
	else
		pdata->osc_xin = -1;

	ret = of_property_read_u32(np, "rtc_osc_xout", &val);
	if (!ret)
		pdata->osc_xout = val;
	else
		pdata->osc_xout = -1;

	return 0;
}

static int s2mpu12_i2c_probe(struct i2c_client *i2c)
{
	struct s2mpu12_platform_data *pdata;
	struct s2mpu12_dev *s2mpu12;
	u8 reg_data;
	int ret;

	pr_info("%s:%s\n", MFD_DEV_NAME, __func__);

	/* acpm_mfd_node and the irq data exist once */
	if (acpm_mfd_node)
		return -EBUSY;

	s2mpu12 = kzalloc(sizeof(struct s2mpu12_dev), GFP_KERNEL);
	if (!s2mpu12)
		return -ENOMEM;

	pdata = devm_kzalloc(&i2c->dev, sizeof(struct s2mpu12_platform_data),
			     GFP_KERNEL);
	if (!pdata) {
		ret = -ENOMEM;
		goto err_free;
	}

	ret = of_s2mpu12_dt(&i2c->dev, pdata, s2mpu12);
	if (ret < 0) {
		dev_err(&i2c->dev, "Failed to get device of_node\n");
		goto err_node;
	}

	s2mpu12->dev = &i2c->dev;
	s2mpu12->i2c = i2c;
	s2mpu12->device_type = S2MPU12X;
	s2mpu12->pdata = pdata;
	s2mpu12->wakeup = pdata->wakeup;
	mutex_init(&s2mpu12->i2c_lock);

	i2c->addr = I2C_ADDR_TOP;	/* forced COMMON address */

	/*
	 * First contact with the power firmware. -EPROBE_DEFER if its driver
	 * is not there yet.
	 */
	ret = s2mpu12_read_reg(i2c, S2MPU12_PMIC_CHIPID, &reg_data);
	if (ret < 0) {
		dev_err_probe(&i2c->dev, ret, "failed to read the chip ID\n");
		goto err_node;
	}
	s2mpu12->pmic_rev = reg_data;

	pr_info("%s device found: rev.0x%2x\n", __func__, s2mpu12->pmic_rev);

	pdata->irq_base = irq_alloc_descs(-1, 0, S2MPU12_IRQ_NR, -1);
	if (pdata->irq_base < 0) {
		pr_err("%s:%s irq_alloc_descs Fail! ret(%d)\n",
			MFD_DEV_NAME, __func__, pdata->irq_base);
		ret = pdata->irq_base;
		goto err_node;
	}
	s2mpu12->irq_base = pdata->irq_base;

	s2mpu12->pmic = i2c_new_dummy_device(i2c->adapter, I2C_ADDR_PMIC);
	s2mpu12->rtc = i2c_new_dummy_device(i2c->adapter, I2C_ADDR_RTC);
	s2mpu12->close = i2c_new_dummy_device(i2c->adapter, I2C_ADDR_CLOSE);
	if (IS_ERR(s2mpu12->pmic) || IS_ERR(s2mpu12->rtc) || IS_ERR(s2mpu12->close)) {
		dev_err(&i2c->dev, "failed to add the register banks\n");
		ret = -ENODEV;
		goto err_clients;
	}

	i2c->dev.platform_data = pdata;
	i2c_set_clientdata(i2c, s2mpu12);
	i2c_set_clientdata(s2mpu12->pmic, s2mpu12);
	i2c_set_clientdata(s2mpu12->rtc, s2mpu12);
	i2c_set_clientdata(s2mpu12->close, s2mpu12);

	ret = s2mpu12_irq_init(s2mpu12);
	if (ret < 0)
		goto err_data;

	/* The power key and clock drivers' suspend needs this set before them */
	device_init_wakeup(s2mpu12->dev, pdata->wakeup);

	ret = mfd_add_devices(s2mpu12->dev, -1, s2mpu12_devs,
			      ARRAY_SIZE(s2mpu12_devs), NULL, 0, NULL);
	if (ret < 0)
		goto err_mfd;

	return 0;

err_mfd:
	device_init_wakeup(s2mpu12->dev, false);
	s2mpu12_irq_exit(s2mpu12);
err_data:
	i2c->dev.platform_data = NULL;
	i2c_set_clientdata(i2c, NULL);
err_clients:
	i2c_unregister_device(s2mpu12->close);
	i2c_unregister_device(s2mpu12->rtc);
	i2c_unregister_device(s2mpu12->pmic);
	irq_free_descs(pdata->irq_base, S2MPU12_IRQ_NR);
err_node:
	acpm_mfd_node = NULL;
err_free:
	kfree(s2mpu12);
	return ret;
}

static const struct i2c_device_id s2mpu12_i2c_id[] = {
	{ MFD_DEV_NAME, TYPE_S2MPU12 },
	{ }
};
MODULE_DEVICE_TABLE(i2c, s2mpu12_i2c_id);

static const struct of_device_id s2mpu12_i2c_dt_ids[] = {
	{ .compatible = "samsung,s2mpu12mfd" },
	{ },
};
MODULE_DEVICE_TABLE(of, s2mpu12_i2c_dt_ids);

static int s2mpu12_suspend(struct device *dev)
{
	struct i2c_client *i2c = container_of(dev, struct i2c_client, dev);
	struct s2mpu12_dev *s2mpu12 = i2c_get_clientdata(i2c);

	dev->power.must_resume = true;

	if (device_may_wakeup(dev))
		enable_irq_wake(s2mpu12->irq);

	disable_irq(s2mpu12->irq);

	return 0;
}

static int s2mpu12_resume(struct device *dev)
{
	struct i2c_client *i2c = container_of(dev, struct i2c_client, dev);
	struct s2mpu12_dev *s2mpu12 = i2c_get_clientdata(i2c);

#if !IS_ENABLED(CONFIG_SAMSUNG_PRODUCT_SHIP)
	pr_info("%s:%s\n", MFD_DEV_NAME, __func__);
#endif /* CONFIG_SAMSUNG_PRODUCT_SHIP */

	if (device_may_wakeup(dev))
		disable_irq_wake(s2mpu12->irq);

	enable_irq(s2mpu12->irq);

	return 0;
}

static const struct dev_pm_ops s2mpu12_pm = {
	.suspend_late = s2mpu12_suspend,
	.resume_early = s2mpu12_resume,
};

static struct i2c_driver s2mpu12_i2c_driver = {
	.driver		= {
		.name	= MFD_DEV_NAME,
		.pm	= pm_sleep_ptr(&s2mpu12_pm),
		.of_match_table	= s2mpu12_i2c_dt_ids,
		/* Regulators, keys and the clock hang on it: it stays bound */
		.suppress_bind_attrs = true,
	},
	.probe		= s2mpu12_i2c_probe,
	.id_table	= s2mpu12_i2c_id,
};

static int __init s2mpu12_i2c_init(void)
{
	pr_info("%s:%s\n", MFD_DEV_NAME, __func__);
	return i2c_add_driver(&s2mpu12_i2c_driver);
}
/* init early so consumer devices can complete system boot */
subsys_initcall(s2mpu12_i2c_init);

MODULE_DESCRIPTION("s2mpu12 multi-function core driver");
MODULE_AUTHOR("Samsung Electronics");
MODULE_LICENSE("GPL");
