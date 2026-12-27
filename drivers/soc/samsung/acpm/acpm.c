// SPDX-License-Identifier: GPL-2.0-only
/*
 * APM power firmware: plugins, timer and shutdown commands.
 *
 * Copyright (c) 2015 Samsung Electronics Co., Ltd.
 *		http://www.samsung.com
 *
 * From the Galaxy A13's 5.10 kernel. Differences for 6.12:
 *  - Plugin entries and names are copied out of SRAM, see acpm_ipc.c.
 *  - A plugin whose file cannot be loaded, or does not fit, is not attached.
 *  - Nothing waits for "ipc_done" any more. It was set by the same function
 *    that then waited for it.
 */

#include <linux/debugfs.h>
#include <linux/firmware.h>
#include <linux/init.h>
#include <linux/io.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/sched/clock.h>
#include <linux/slab.h>

#include "acpm.h"
#include "acpm_ipc.h"
#include "fw_header/framework.h"

#define FW_NAME_LEN	52

static void __iomem *fvmap_base_address;

static struct acpm_info *exynos_acpm;

static int acpm_send_data(struct device_node *node, struct ipc_config *config)
{
	unsigned int channel_num, size;
	int ret;

	ret = acpm_ipc_request_channel(node, NULL, &channel_num, &size);
	if (ret) {
		pr_err("%s ipc request_channel fail: %d\n", __func__, ret);
		return ret;
	}

	ret = acpm_ipc_send_data(channel_num, config);
	acpm_ipc_release_channel(node, channel_num);

	return ret;
}

static int handle_dynamic_plugin(struct device_node *node, unsigned int id, unsigned int attach)
{
	unsigned int cmd[4] = {0, };
	struct ipc_config config = {
		.cmd = cmd,
		.response = true,
	};
	int ret;

	if (attach)
		cmd[0] = (1 << ACPM_IPC_PROTOCOL_DP_A);
	else
		cmd[0] = (1 << ACPM_IPC_PROTOCOL_DP_D);

	cmd[0] |= id << ACPM_IPC_PROTOCOL_ID;

	ret = acpm_send_data(node, &config);
	if (!ret)
		pr_info("[ACPM] plugin(id = %d) %s done!\n", id,
				attach ? "attach" : "detach");

	return ret;
}

static int firmware_update(struct device *dev, u32 offset, const char *fw_name)
{
	const struct firmware *fw_entry = NULL;
	int err;

	dev_info(dev, "Loading %s firmware ...\n", fw_name);
	err = request_firmware_direct(&fw_entry, fw_name, dev);
	if (err) {
		dev_err(dev, "firmware request FAIL: %d\n", err);
		return err;
	}

	if (!acpm_sram_range_ok(offset, fw_entry->size)) {
		dev_err(dev, "%s does not fit: %zu bytes\n", fw_name, fw_entry->size);
		err = -EFBIG;
	} else {
		memcpy_toio(acpm_srambase + offset, fw_entry->data, fw_entry->size);
	}

	release_firmware(fw_entry);

	return err;
}

void __iomem *get_fvmap_base(void)
{
	return fvmap_base_address;
}
EXPORT_SYMBOL_GPL(get_fvmap_base);

static void plugin_name(u32 offset, char *name)
{
	int i;

	memset(name, 0, FW_NAME_LEN);
	if (!offset)
		return;

	for (i = 0; i < FW_NAME_LEN - 1 && acpm_sram_range_ok(offset + i, 1); i++) {
		name[i] = readb(acpm_srambase + offset + i);
		if (!name[i])
			break;
	}
}

/* The device tree can name another file than the firmware does */
static int plugin_dt_name(struct device *dev, unsigned int index, char *name)
{
	struct device_node *node __free(device_node) =
		of_get_child_by_name(dev->of_node, "dynamic-plugins");
	const char *fw_name;
	u32 plugin_id;

	if (!node)
		return 0;

	for_each_child_of_node_scoped(node, child) {
		if (of_property_read_u32(child, "plugin-id", &plugin_id) || plugin_id != index)
			continue;

		if (of_property_read_string(child, "fw-name", &fw_name)) {
			dev_err(dev, "fw name of plugin %d is invalid in DT.\n", index);
			return -EINVAL;
		}
		strscpy(name, fw_name, FW_NAME_LEN);
	}

	return 0;
}

static int plugins_init(void)
{
	struct device *dev = exynos_acpm->dev;
	u32 table = acpm_initdata->plugins;
	char fw_name[FW_NAME_LEN];
	struct plugin plugin;
	bool attached, stay;
	u32 base, offset;
	int i, ret = 0;

	if (table % 4 || acpm_initdata->num_plugins > 32 ||
			!acpm_sram_range_ok(table, acpm_initdata->num_plugins * sizeof(plugin))) {
		dev_err(dev, "bad firmware header: %u plugins at 0x%x\n",
				acpm_initdata->num_plugins, table);
		return -EINVAL;
	}

	for (i = 0; i < acpm_initdata->num_plugins; i++) {
		memcpy_fromio(&plugin, acpm_srambase + table + i * sizeof(plugin),
				sizeof(plugin));
		plugin_name(plugin.fw_name, fw_name);
		base = plugin.base_addr & ~0x1;

		dev_info(dev, "plugin %u: %s, base 0x%x size 0x%x, attached %u stay %u\n",
				plugin.id, fw_name, base, plugin.size,
				plugin.is_attached, plugin.stay_attached);

		if (plugin.is_attached > 1 || plugin.stay_attached > 1)
			continue;
		attached = plugin.is_attached;
		stay = plugin.stay_attached;

		if (attached != stay) {
			if (stay) {
				if (!fw_name[0] || !plugin.base_addr) {
					dev_err(dev, "name or base_addr missing on plugin %u.\n",
							plugin.id);
					return -ENOENT;
				}

				ret = plugin_dt_name(dev, i, fw_name);
				if (ret)
					return ret;

				ret = firmware_update(dev, base, fw_name);
				if (ret)
					continue;
			}

			ret = handle_dynamic_plugin(dev->of_node, plugin.id, stay);
			if (ret < 0)
				dev_err(dev, "plugin attach/detach:%u fail! plugin_id:%u, ret:%d",
						stay, plugin.id, ret);

			if (stay && strstr(fw_name, "dvfs") &&
					acpm_sram_range_ok(base, plugin.size))
				fvmap_base_address = acpm_srambase + base + plugin.size;

		} else if (attached && stay) {
			if (!strstr(fw_name, "DVFS") && !strstr(fw_name, "dvfs"))
				continue;

			offset = 0;
			of_property_read_u32(dev->of_node, "fvmap_offset", &offset);
			if (!offset || !of_property_read_bool(dev->of_node, "use-plugin-library"))
				offset += base;

			if (!acpm_sram_range_ok(offset, 4)) {
				dev_err(dev, "voltage table outside SRAM: 0x%x\n", offset);
				continue;
			}
			fvmap_base_address = acpm_srambase + offset;
			dev_info(dev, "voltage table at SRAM + 0x%x\n", offset);
		}
	}

	return ret;
}

#ifdef CONFIG_DEBUG_FS
static int debug_log_level_set(void *data, unsigned long long val)
{
	acpm_fw_log_level((unsigned int)val);

	return 0;
}

static int debug_ipc_loopback_test_get(void *data, unsigned long long *val)
{
	unsigned int cmd[4] = {0, };
	struct ipc_config config = {
		.cmd = cmd,
		.response = true,
	};
	unsigned long long start;
	int ret;

	cmd[0] = (1 << ACPM_IPC_PROTOCOL_TEST);
	cmd[0] |= 0x3 << ACPM_IPC_PROTOCOL_ID;

	start = sched_clock();
	ret = acpm_send_data(exynos_acpm->dev->of_node, &config);
	*val = ret ? 0 : sched_clock() - start;

	return 0;
}

DEFINE_DEBUGFS_ATTRIBUTE(debug_log_level_fops,
		NULL, debug_log_level_set, "%llu\n");
DEFINE_DEBUGFS_ATTRIBUTE(debug_ipc_loopback_test_fops,
		debug_ipc_loopback_test_get, NULL, "%llu\n");

static void acpm_debugfs_init(struct acpm_info *acpm)
{
	struct dentry *den;

	den = debugfs_create_dir("acpm_framework", NULL);
	debugfs_create_file("ipc_loopback_test", 0400, den, acpm, &debug_ipc_loopback_test_fops);
	debugfs_create_file("log_level", 0200, den, NULL, &debug_log_level_fops);
}
#endif

static int acpm_send_stop(unsigned int arg)
{
	unsigned int cmd[4] = {0, };
	struct ipc_config config = {
		.cmd = cmd,
		.response = true,
	};

	cmd[0] = (1 << ACPM_IPC_PROTOCOL_STOP) | arg;

	return acpm_send_data(exynos_acpm->dev->of_node, &config);
}

bool exynos_acpm_timer_ready(void)
{
	return !!smp_load_acquire(&exynos_acpm);
}

u32 exynos_get_peri_timer_icvra(void)
{
	return (EXYNOS_PERI_TIMER_MAX -
		__raw_readl(exynos_acpm->timer_base + EXYNOS_TIMER_APM_TCVR)) &
		EXYNOS_PERI_TIMER_MAX;
}

void exynos_acpm_timer_clear(void)
{
	writel(exynos_acpm->timer_cnt, exynos_acpm->timer_base + EXYNOS_TIMER_APM_TCVR);
}

void exynos_acpm_reboot(void)
{
	int ret;

	if (!exynos_acpm || exynos_acpm->enter_wfi)
		return;

	acpm_ipc_set_waiting_mode(BUSY_WAIT);

	ret = acpm_send_stop(0);
	if (ret) {
		pr_err("[ACPM] acpm enter wfi fail!!\n");
	} else {
		pr_err("[ACPM] wfi done\n");
		exynos_acpm->enter_wfi++;
	}
}
EXPORT_SYMBOL_GPL(exynos_acpm_reboot);

void exynos_acpm_ps_hold_down(void)
{
	int ret;

	if (!exynos_acpm)
		return;

	acpm_ipc_set_waiting_mode(BUSY_WAIT);

	/* The phone is off if this works */
	ret = acpm_send_stop(ACPM_IPC_PS_HOLD_DOWN);

	pr_err("PS HOLD down fail. (ret: %d)\n", ret);
}
EXPORT_SYMBOL_GPL(exynos_acpm_ps_hold_down);

static int acpm_probe(struct platform_device *pdev)
{
	struct device_node *node = pdev->dev.of_node;
	struct acpm_info *acpm;

	if (!node) {
		dev_err(&pdev->dev, "driver doesnt support non-dt devices\n");
		return -ENODEV;
	}

	/* The mailbox has its own node, which comes after this one */
	if (!acpm_initdata || !acpm_sram_range_ok(0, 0))
		return -EPROBE_DEFER;

	acpm = devm_kzalloc(&pdev->dev, sizeof(struct acpm_info), GFP_KERNEL);
	if (!acpm)
		return -ENOMEM;

	acpm->dev = &pdev->dev;

	acpm->timer_base = devm_platform_ioremap_resource_byname(pdev, "timer_apm");
	if (IS_ERR(acpm->timer_base))
		return dev_err_probe(&pdev->dev, PTR_ERR(acpm->timer_base),
				"could not find timer base addr\n");

	if (of_property_read_u32(node, "peritimer-cnt", &acpm->timer_cnt)) {
		dev_warn(&pdev->dev, "No matching property: peritimer-cnt\n");
		acpm->timer_cnt = EXYNOS_PERI_TIMER_MAX;
	}

	smp_store_release(&exynos_acpm, acpm);

#ifdef CONFIG_DEBUG_FS
	acpm_debugfs_init(acpm);
#endif

	exynos_acpm_timer_clear();

	acpm_ipc_set_waiting_mode(BUSY_WAIT);
	plugins_init();
	dev_info(&pdev->dev, "acpm probe done.\n");

	return 0;
}

static const struct of_device_id acpm_ipc_match[] = {
	{ .compatible = "samsung,exynos-acpm-ipc" },
	{},
};

static struct platform_driver samsung_acpm_ipc_driver = {
	.probe	= acpm_ipc_probe,
	.driver	= {
		.name = "exynos-acpm-ipc",
		.of_match_table	= acpm_ipc_match,
		.suppress_bind_attrs = true,
	},
};

static const struct of_device_id acpm_match[] = {
	{ .compatible = "samsung,exynos-acpm" },
	{},
};

static struct platform_driver samsung_acpm_driver = {
	.probe	= acpm_probe,
	.driver	= {
		.name = "exynos-acpm",
		.of_match_table	= acpm_match,
		.suppress_bind_attrs = true,
	},
};

/*
 * Built in, unlike in 5.10. The devices exist from arch_initcall_sync on, so
 * each of these two probes here, the mailbox first. The power chip's drivers
 * use the same initcall level and are linked after drivers/soc.
 */
static int __init exynos_acpm_init(void)
{
	int ret;

	ret = platform_driver_register(&samsung_acpm_ipc_driver);
	if (ret)
		return ret;

	return platform_driver_register(&samsung_acpm_driver);
}
subsys_initcall(exynos_acpm_init);
