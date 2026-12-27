/*
 * Samsung Exynos5 SoC series Flash driver
 *
 *
 * Copyright (c) 2016 Samsung Electronics Co., Ltd
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 2 as
 * published by the Free Software Foundation.
 */

#include <linux/of.h>
#include <linux/gpio.h>
#include <linux/slab.h>
#include <linux/module.h>
#include <linux/moduleparam.h>
#include <linux/platform_device.h>
#include <linux/of_gpio.h>

#include <linux/videodev2.h>
#include <videodev2_exynos_camera.h>

#include "is-device-sensor.h"
#include "is-device-sensor-peri.h"
#include "is-core.h"

#include <linux/leds-aw36518.h>

static int flash_aw36518_init(struct v4l2_subdev *subdev, u32 val)
{
	return 0;
}

static int flash_aw36518_s_ctrl(struct v4l2_subdev *subdev, struct v4l2_control *ctrl)
{
	int ret = 0;
	int mode;
	struct is_flash *flash = NULL;

	FIMC_BUG(!subdev);

	flash = (struct is_flash *)v4l2_get_subdevdata(subdev);
	FIMC_BUG(!flash);

	switch (ctrl->id) {
	case V4L2_CID_FLASH_SET_INTENSITY:
		/* TODO : Check min/max intensity */
		if (ctrl->value < 0) {
			err("failed to flash set intensity: %d\n", ctrl->value);
			ret = -EINVAL;
			goto p_err;
		}
		flash->flash_data.intensity = ctrl->value;
		break;
	case V4L2_CID_FLASH_SET_FIRING_TIME:
		/* TODO : Check min/max firing time */
		if (ctrl->value < 0) {
			err("failed to flash set firing time: %d\n", ctrl->value);
			ret = -EINVAL;
			goto p_err;
		}
		flash->flash_data.firing_time_us = ctrl->value;
		break;
	case V4L2_CID_FLASH_SET_FIRE:
		mode = flash->flash_data.mode;
		if (mode == CAM2_FLASH_MODE_OFF) {
			ret = aw36518_fled_mode_ctrl(AW36518_FLED_MODE_OFF, 0);
			if (ret)
				err("%s off fail", __func__);
		} else if (mode == CAM2_FLASH_MODE_SINGLE) {
			ret = aw36518_fled_mode_ctrl(AW36518_FLED_MODE_MAIN_FLASH, 0);
			if (ret)
				err("%s capture flash on fail",__func__);
		} else if (mode == CAM2_FLASH_MODE_TORCH) {
			ret = aw36518_fled_mode_ctrl(AW36518_FLED_MODE_PRE_FLASH, 0);
			if (ret)
				err("%s torch flash on fail", __func__);
		} else {
			err("%s Invalid flash mode", __func__);
		}
		break;
	default:
		err("err!!! Unknown CID(%#x)", ctrl->id);
		ret = -EINVAL;
		goto p_err;
	}

p_err:
	return ret;
}

/* the 5.10 camera core sends its controls through ioctl; 4.19 called .s_ctrl */
static long flash_aw36518_ioctl(struct v4l2_subdev *subdev, unsigned int cmd, void *arg)
{
	if (cmd == SENSOR_IOCTL_FLS_S_CTRL)
		return flash_aw36518_s_ctrl(subdev, arg);

	/* SENSOR_IOCTL_FLS_G_CTRL is only for chips with their own pre-flash delay */
	return -ENOIOCTLCMD;
}

static const struct v4l2_subdev_core_ops core_ops = {
	.init = flash_aw36518_init,
	.ioctl = flash_aw36518_ioctl,
};

static const struct v4l2_subdev_ops subdev_ops = {
	.core = &core_ops,
};
static int flash_aw36518_probe(struct device *dev, struct i2c_client *client)
{
	int ret = 0;
	struct is_core *core;
	struct v4l2_subdev *subdev_flash;
	struct is_device_sensor *device;
	struct is_flash *flash;
	struct device_node *dnode;
	const u32 *sensor_id_spec;
	u32 sensor_id_len;
	u32 sensor_id[IS_SENSOR_COUNT];
	int i;

	FIMC_BUG(!dev);

	if (!is_core_ready())
		return -EPROBE_DEFER;

	pr_info("%s start\n", __func__);
	dnode = dev->of_node;

	core = (struct is_core *)dev_get_drvdata(is_dev);
	if (!core) {
		pr_info("core device is not yet probed");
		ret = -EPROBE_DEFER;
		goto p_err;
	}

	sensor_id_spec = of_get_property(dnode, "id", &sensor_id_len);
	if (!sensor_id_spec) {
		ret = -EINVAL;
		err("sensor_id num read is fail(%d)", ret);
		goto p_err;
	}

	sensor_id_len /= (unsigned int)sizeof(*sensor_id_spec);
	if (sensor_id_len > IS_SENSOR_COUNT) {
		err("too many sensor ids: %u", sensor_id_len);
		ret = -EINVAL;
		goto p_err;
	}

	ret = of_property_read_u32_array(dnode, "id", sensor_id, sensor_id_len);
	if (ret) {
		err("sensor_id read is fail(%d)", ret);
		goto p_err;
	}

	for (i = 0; i < sensor_id_len; i++) {
		device = &core->sensor[sensor_id[i]];
		if (!device) {
			err("sensor device is NULL");
			ret = -EPROBE_DEFER;
			goto p_err;
		}
	}

	flash = kzalloc(sizeof(struct is_flash) * sensor_id_len, GFP_KERNEL);
	if (!flash) {
		err("flash is NULL");
		ret = -ENOMEM;
		goto p_err;
	}

	subdev_flash = kzalloc(sizeof(struct v4l2_subdev) * sensor_id_len, GFP_KERNEL);
	if (!subdev_flash) {
		err("subdev_flash is NULL");
		ret = -ENOMEM;
		kfree(flash);
		goto p_err;
	}

	for (i = 0; i < sensor_id_len; i++) {
		pr_info("%s sensor_id %d\n", __func__, sensor_id[i]);
		flash[i].id = FLADRV_NAME_AW36518;
		flash[i].subdev = &subdev_flash[i];
		flash[i].client = client;

		flash[i].flash_data.mode = CAM2_FLASH_MODE_OFF;
		flash[i].flash_data.intensity = 255; /* TODO: Need to figure out min/max range */
		flash[i].flash_data.firing_time_us = 1 * 1000 * 1000; /* Max firing time is 1sec */

		device = &core->sensor[sensor_id[i]];
		device->subdev_flash = &subdev_flash[i];
		device->flash = &flash[i];

		if (client)
			v4l2_i2c_subdev_init(&subdev_flash[i], client, &subdev_ops);
		else
			v4l2_subdev_init(&subdev_flash[i], &subdev_ops);

		v4l2_set_subdevdata(&subdev_flash[i], &flash[i]);
		v4l2_set_subdev_hostdata(&subdev_flash[i], device);
		snprintf(subdev_flash[i].name, sizeof(subdev_flash[i].name),
					"flash-subdev.%d", flash[i].id);

		pr_info("%s done\n", __func__);
	}

p_err:
	return ret;
}
static int flash_aw36518_platform_probe(struct platform_device *pdev)
{
	int ret = 0;
	struct device *dev;

	FIMC_BUG(!pdev);

	dev = &pdev->dev;

	ret = flash_aw36518_probe(dev, NULL);
	if (ret < 0) {
		if (ret != -EPROBE_DEFER)
			pr_err("flash aw36518 probe fail(%d)\n", ret);
		goto p_err;
	}

	pr_info("%s done\n", __func__);
p_err:
	return ret;
}

static const struct of_device_id exynos_is_sensor_flash_aw36518_match[] = {
	{
		.compatible = "samsung,sensor-flash-aw36518",
	},
	{},
};
MODULE_DEVICE_TABLE(of, exynos_is_sensor_flash_aw36518_match);

/* register platform driver */
static struct platform_driver sensor_flash_aw36518_platform_driver = {
	.probe = flash_aw36518_platform_probe,
	.driver = {
		.name   = "FIMC-IS-SENSOR-FLASH-AW36518-PLATFORM",
		.owner  = THIS_MODULE,
		.of_match_table = exynos_is_sensor_flash_aw36518_match,
	}
};

/* no platform_driver_probe() as in 4.19: that could not wait for the camera core */
builtin_platform_driver(sensor_flash_aw36518_platform_driver);
