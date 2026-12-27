// SPDX-License-Identifier: GPL-2.0-only
/*
 * PMIC register access through the power firmware.
 *
 * Copyright (c) 2016 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * From the Galaxy A13's 5.10 kernel. The messages are the same. The five
 * functions share their send code, and a failure that the firmware reports
 * (a positive number) becomes -EIO: several callers test for "< 0" only.
 */

#include <linux/errno.h>
#include <linux/export.h>
#include <linux/kernel.h>
#include <linux/of.h>
#include <soc/samsung/acpm_ipc_ctrl.h>
#include <soc/samsung/acpm_mfd.h>

static int acpm_mfd_send(struct device_node *acpm_mfd_node, unsigned int *command,
		const char *func)
{
	struct ipc_config config = {
		.cmd = command,
		.response = true,
	};
	unsigned int channel_num, size;
	unsigned int target = command[0];
	int ret;

	ret = acpm_ipc_request_channel(acpm_mfd_node, NULL, &channel_num, &size);
	if (ret) {
		if (ret != -EPROBE_DEFER)
			pr_err(ACPM_MFD_PREFIX "%s ipc request_channel fail: %d\n",
					func, ret);
		return ret;
	}

	ret = acpm_ipc_send_data(channel_num, &config);
	acpm_ipc_release_channel(acpm_mfd_node, channel_num);
	if (ret) {
		pr_err_ratelimited(ACPM_MFD_PREFIX "%s 0x%04x - acpm_ipc_send_data fail: %d\n",
				func, target, ret);
		return ret;
	}

	ret = read_protocol(command[1], RETURN);
	if (ret) {
		pr_err_ratelimited(ACPM_MFD_PREFIX "%s 0x%04x - APM's speedy fail: %d\n",
				func, target, ret);
		return -EIO;
	}

	return 0;
}

static unsigned int acpm_mfd_target(u8 channel, u16 type, u8 reg)
{
	return set_protocol(type, TYPE) | set_protocol(reg, REG) |
		set_protocol(channel, CHANNEL);
}

int exynos_acpm_read_reg(struct device_node *acpm_mfd_node, u8 channel, u16 type, u8 reg, u8 *dest)
{
	unsigned int command[4] = {0,};
	int ret;

	command[0] = acpm_mfd_target(channel, type, reg);
	command[1] = set_protocol(FUNC_READ, FUNC);

	ret = acpm_mfd_send(acpm_mfd_node, command, __func__);
	if (ret)
		return ret;

	*dest = read_protocol(command[1], DEST);

	return 0;
}
EXPORT_SYMBOL_GPL(exynos_acpm_read_reg);

int exynos_acpm_bulk_read(struct device_node *acpm_mfd_node, u8 channel, u16 type, u8 reg, int count, u8 *buf)
{
	unsigned int command[4] = {0,};
	int i, ret;

	/* Two words of the message carry the data */
	if (count < 1 || count > 8)
		return -EINVAL;

	command[0] = acpm_mfd_target(channel, type, reg);
	command[1] = set_protocol(FUNC_BULK_READ, FUNC) | set_protocol(count, CNT);

	ret = acpm_mfd_send(acpm_mfd_node, command, __func__);
	if (ret)
		return ret;

	for (i = 0; i < count; i++) {
		if (i < 4)
			buf[i] = read_bulk_protocol(command[2], BULK_VAL, i);
		else
			buf[i] = read_bulk_protocol(command[3], BULK_VAL, i - 4);
	}

	return 0;
}
EXPORT_SYMBOL_GPL(exynos_acpm_bulk_read);

int exynos_acpm_write_reg(struct device_node *acpm_mfd_node, u8 channel, u16 type, u8 reg, u8 value)
{
	unsigned int command[4] = {0,};

	command[0] = acpm_mfd_target(channel, type, reg);
	command[1] = set_protocol(FUNC_WRITE, FUNC) | set_protocol(value, WRITE_VAL);

	return acpm_mfd_send(acpm_mfd_node, command, __func__);
}
EXPORT_SYMBOL_GPL(exynos_acpm_write_reg);

int exynos_acpm_bulk_write(struct device_node *acpm_mfd_node, u8 channel, u16 type, u8 reg, int count, u8 *buf)
{
	unsigned int command[4] = {0,};
	int i;

	if (count < 1 || count > 8)
		return -EINVAL;

	command[0] = acpm_mfd_target(channel, type, reg);
	command[1] = set_protocol(FUNC_BULK_WRITE, FUNC) | set_protocol(count, CNT);

	for (i = 0; i < count; i++) {
		if (i < 4)
			command[2] |= set_bulk_protocol((u32)buf[i], BULK_VAL, i);
		else
			command[3] |= set_bulk_protocol((u32)buf[i], BULK_VAL, i - 4);
	}

	return acpm_mfd_send(acpm_mfd_node, command, __func__);
}
EXPORT_SYMBOL_GPL(exynos_acpm_bulk_write);

int exynos_acpm_update_reg(struct device_node *acpm_mfd_node, u8 channel, u16 type, u8 reg, u8 value, u8 mask)
{
	unsigned int command[4] = {0,};

	command[0] = acpm_mfd_target(channel, type, reg);
	command[1] = set_protocol(FUNC_UPDATE, FUNC)
			| set_protocol(value, UPDATE_VAL)
			| set_protocol(mask, UPDATE_MASK);

	return acpm_mfd_send(acpm_mfd_node, command, __func__);
}
EXPORT_SYMBOL_GPL(exynos_acpm_update_reg);
