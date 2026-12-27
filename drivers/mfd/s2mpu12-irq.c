// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * s2mpu12-irq.c - Interrupt controller support for S2MPU12
 *
 * Copyright (C) 2022 Samsung Electronics Co.Ltd
 *
 * From the Galaxy A13's 5.10 kernel. The audio codec shares the interrupt
 * line. Reading its interrupt registers clears them, so they have to be read
 * even if no codec driver is there: the line stays active otherwise.
 */

#include <linux/err.h>
#include <linux/irq.h>
#include <linux/interrupt.h>
#include <linux/mfd/samsung/s2mpu12.h>
#include <linux/mfd/samsung/s2mpu12-regulator.h>
#include <linux/of_irq.h>
#include <linux/sizes.h>
#include <linux/io.h>
#include <linux/workqueue.h>
#include <soc/samsung/acpm_mfd.h>
#include <sound/aud3004x.h>
#define S2MPU12_IBI_CNT		4

static u8 irq_reg[S2MPU12_IRQ_GROUP_NR];

/* Codec side of the shared interrupt line, read through ACPM like the PMIC */
#define CODEC_I2C_ADDR		0x07
#define CODEC_REG_INT1		0x01
#define CODEC_REG_INT1_MASK	0x08
#define CODEC_REG_STATUS	0xF0
#define CODEC_IRQ_GROUP_NR	6
#define CODEC_IRQ_CNT		8	/* six interrupt and two status registers */
static u8 irq_codec[CODEC_IRQ_CNT];
static bool codec_irq_flag;

static const u8 s2mpu12_mask_reg[] = {
	[PMIC_INT1] = S2MPU12_PMIC_INT1M,
	[PMIC_INT2] = S2MPU12_PMIC_INT2M,
	[PMIC_INT3] = S2MPU12_PMIC_INT3M,
	[PMIC_INT4] = S2MPU12_PMIC_INT4M,
	[PMIC_INT5] = S2MPU12_PMIC_INT5M,
	[PMIC_INT6] = S2MPU12_PMIC_INT6M,
};

static struct i2c_client *get_i2c(struct s2mpu12_dev *s2mpu12,
				  enum s2mpu12_irq_source src)
{
	switch (src) {
	case PMIC_INT1 ... PMIC_INT6:
		return s2mpu12->pmic;
	default:
		return ERR_PTR(-EINVAL);
	}
}

struct s2mpu12_irq_data {
	int mask;
	enum s2mpu12_irq_source group;
};

#define DECLARE_IRQ(idx, _group, _mask)		\
	[(idx)] = { .group = (_group), .mask = (_mask) }
static const struct s2mpu12_irq_data s2mpu12_irqs[] = {
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_PWRONR_INT1,	PMIC_INT1, 1 << 1),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_PWRONF_INT1,	PMIC_INT1, 1 << 0),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_JIGONBF_INT1,	PMIC_INT1, 1 << 2),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_JIGONBR_INT1,	PMIC_INT1, 1 << 3),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_ACOKBF_INT1,	PMIC_INT1, 1 << 4),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_ACOKBR_INT1,	PMIC_INT1, 1 << 5),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_PWRON1S_INT1,	PMIC_INT1, 1 << 6),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_MRB_INT1,		PMIC_INT1, 1 << 7),

	DECLARE_IRQ(S2MPU12_PMIC_IRQ_RTC60S_INT2,	PMIC_INT2, 1 << 0),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_RTCA1_INT2,	PMIC_INT2, 1 << 1),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_RTCA0_INT2,	PMIC_INT2, 1 << 2),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_SMPL_INT2,		PMIC_INT2, 1 << 3),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_RTC1S_INT2,	PMIC_INT2, 1 << 4),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_WTSR_INT2,		PMIC_INT2, 1 << 5),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_WRSTB_INT2,	PMIC_INT2, 1 << 7),

	DECLARE_IRQ(S2MPU12_PMIC_IRQ_OCPB1_INT3,	PMIC_INT3, 1 << 0),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_OCPB2_INT3,	PMIC_INT3, 1 << 1),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_OCPB3_INT3,	PMIC_INT3, 1 << 2),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_OCPB4_INT3,	PMIC_INT3, 1 << 3),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_OCPB5_INT3,	PMIC_INT3, 1 << 4),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_OCPBST_INT3,	PMIC_INT3, 1 << 5),

	DECLARE_IRQ(S2MPU12_PMIC_IRQ_OI_B1_INT5,	PMIC_INT5, 1 << 0),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_OI_B2_INT5,	PMIC_INT5, 1 << 1),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_OI_B3_INT5,	PMIC_INT5, 1 << 2),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_OI_B4_INT5,	PMIC_INT5, 1 << 3),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_OI_B5_INT5,	PMIC_INT5, 1 << 4),

	DECLARE_IRQ(S2MPU12_PMIC_IRQ_INT120C_INT6,	PMIC_INT6, 1 << 2),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_INT140C_INT6,	PMIC_INT6, 1 << 3),
	DECLARE_IRQ(S2MPU12_PMIC_IRQ_TSD_INT6,		PMIC_INT6, 1 << 4),
};

static void s2mpu12_irq_lock(struct irq_data *data)
{
	struct s2mpu12_dev *s2mpu12 = irq_get_chip_data(data->irq);

	mutex_lock(&s2mpu12->irqlock);
}

static void s2mpu12_irq_sync_unlock(struct irq_data *data)
{
	struct s2mpu12_dev *s2mpu12 = irq_get_chip_data(data->irq);
	int i;

	for (i = 0; i < S2MPU12_IRQ_GROUP_NR; i++) {
		u8 mask_reg = s2mpu12_mask_reg[i];
		struct i2c_client *i2c = get_i2c(s2mpu12, i);

		if (mask_reg == S2MPU12_REG_INVALID ||
				IS_ERR_OR_NULL(i2c))
			continue;
		s2mpu12->irq_masks_cache[i] = s2mpu12->irq_masks_cur[i];

		s2mpu12_write_reg(i2c, s2mpu12_mask_reg[i],
				s2mpu12->irq_masks_cur[i]);
	}

	mutex_unlock(&s2mpu12->irqlock);
}

static inline const struct s2mpu12_irq_data *
irq_to_s2mpu12_irq(struct s2mpu12_dev *s2mpu12, int irq)
{
	return &s2mpu12_irqs[irq - s2mpu12->irq_base];
}

static void s2mpu12_irq_mask(struct irq_data *data)
{
	struct s2mpu12_dev *s2mpu12 = irq_get_chip_data(data->irq);
	const struct s2mpu12_irq_data *irq_data =
	    irq_to_s2mpu12_irq(s2mpu12, data->irq);

	if (irq_data->group >= S2MPU12_IRQ_GROUP_NR)
		return;

	s2mpu12->irq_masks_cur[irq_data->group] |= irq_data->mask;
}

static void s2mpu12_irq_unmask(struct irq_data *data)
{
	struct s2mpu12_dev *s2mpu12 = irq_get_chip_data(data->irq);
	const struct s2mpu12_irq_data *irq_data =
	    irq_to_s2mpu12_irq(s2mpu12, data->irq);

	if (irq_data->group >= S2MPU12_IRQ_GROUP_NR)
		return;

	s2mpu12->irq_masks_cur[irq_data->group] &= ~irq_data->mask;
}

static struct irq_chip s2mpu12_irq_chip = {
	.name			= MFD_DEV_NAME,
	.irq_bus_lock		= s2mpu12_irq_lock,
	.irq_bus_sync_unlock	= s2mpu12_irq_sync_unlock,
	.irq_mask		= s2mpu12_irq_mask,
	.irq_unmask		= s2mpu12_irq_unmask,
};

static void s2mpu12_report_irq(struct s2mpu12_dev *s2mpu12)
{
	int i;

	/* Apply masking */
	for (i = 0; i < S2MPU12_IRQ_GROUP_NR; i++)
		irq_reg[i] &= ~s2mpu12->irq_masks_cur[i];

	/* Report */
	for (i = 0; i < S2MPU12_IRQ_NR; i++) {
		if (irq_reg[s2mpu12_irqs[i].group] & s2mpu12_irqs[i].mask)
			handle_nested_irq(s2mpu12->irq_base + i);
	}
}

static int s2mpu12_power_key_detection(struct s2mpu12_dev *s2mpu12)
{
	int ret, i;
	u8 val;

	/* Determine falling/rising edge for PWR_ON key */
	if ((irq_reg[PMIC_INT1] & 0x3) == 0x3) {
		ret = s2mpu12_read_reg(s2mpu12->pmic,
				       S2MPU12_PMIC_STATUS1, &val);
		if (ret) {
			pr_err("%s: fail to read register\n", __func__);
			goto power_key_err;
		}
		irq_reg[PMIC_INT1] &= 0xFC;

		if (val & S2MPU12_STATUS1_PWRON) {
			irq_reg[PMIC_INT1] = S2MPU12_FALLING_EDGE;
			s2mpu12_report_irq(s2mpu12);

			/* clear irq */
			for (i = 0; i < S2MPU12_IRQ_GROUP_NR; i++)
				irq_reg[i] &= 0x00;

			irq_reg[PMIC_INT1] = S2MPU12_RISING_EDGE;
		} else {
			irq_reg[PMIC_INT1] = S2MPU12_RISING_EDGE;
			s2mpu12_report_irq(s2mpu12);

			/* clear irq */
			for (i = 0; i < S2MPU12_IRQ_GROUP_NR; i++)
				irq_reg[i] &= 0x00;

			irq_reg[PMIC_INT1] = S2MPU12_FALLING_EDGE;
		}
	}
	return 0;

power_key_err:
	return 1;
}

static void s2mpu12_irq_work_func(struct work_struct *work)
{
	pr_info("%s: master pmic interrupt"
		"(0x%02x, 0x%02x, 0x%02x, 0x%02x, 0x%02x, 0x%02x)\n",
		 __func__,
		 irq_reg[PMIC_INT1], irq_reg[PMIC_INT2],
		 irq_reg[PMIC_INT3], irq_reg[PMIC_INT4],
		 irq_reg[PMIC_INT5], irq_reg[PMIC_INT6]);
}

static int s2mpu12_pmic_notifier(struct s2mpu12_dev *s2mpu12)
{
	int ret;

	queue_delayed_work(s2mpu12->irq_wqueue, &s2mpu12->irq_work, 0);

	/* Power-key W/A */
	ret = s2mpu12_power_key_detection(s2mpu12);
	if (ret) {
		pr_err("%s: POWER-KEY detection error\n", __func__);
		return 1;
	}
	/* Report IRQ */
	s2mpu12_report_irq(s2mpu12);

	return 0;
}

static int s2mpu12_ibi_notifier(struct s2mpu12_dev *s2mpu12, u8 *ibi_src)
{
	int ret = 0, i;
	u8 state = ibi_src[0];

	if (state & S2MPU12_IBI0_CODEC || state & S2MPU12_IBI0_PMIC_M) {
		for (i = PMIC_INT1; i <= PMIC_INT6; i++) {
			if (irq_reg[i]) {
				ret = s2mpu12_pmic_notifier(s2mpu12);
				break;
			}
		}
#if IS_ENABLED(CONFIG_SND_SOC_AUD3004X_5PIN)
		if (codec_irq_flag && aud3004x_notifier_flag()) {
			aud3004x_call_notifier(irq_codec, CODEC_IRQ_CNT);
			codec_irq_flag = false;
		} else if (codec_irq_flag) {
			pr_err_ratelimited("%s: codec handler not registered!\n",
					   __func__);
		}
#endif
		if (ret)
			return 1;
	}
	return 0;
}

static void s2mpu12_read_codec_irq(struct s2mpu12_dev *s2mpu12)
{
	struct device_node *np = s2mpu12->dev->of_node;
	u8 mask[CODEC_IRQ_GROUP_NR];
	int i;

	if (exynos_acpm_bulk_read(np, 0, CODEC_I2C_ADDR, CODEC_REG_INT1_MASK,
				  CODEC_IRQ_GROUP_NR, mask) ||
	    exynos_acpm_bulk_read(np, 0, CODEC_I2C_ADDR, CODEC_REG_INT1,
				  CODEC_IRQ_GROUP_NR, irq_codec) ||
	    exynos_acpm_bulk_read(np, 0, CODEC_I2C_ADDR, CODEC_REG_STATUS,
				  CODEC_IRQ_CNT - CODEC_IRQ_GROUP_NR,
				  &irq_codec[CODEC_IRQ_GROUP_NR])) {
		pr_err_ratelimited("%s: fail to read codec interrupt\n", __func__);
		return;
	}

	for (i = 0; i < CODEC_IRQ_GROUP_NR; i++) {
		irq_codec[i] &= ~mask[i];
		if (irq_codec[i])
			codec_irq_flag = true;
	}
}

static int s2mpu12_check_ibi_source(struct s2mpu12_dev *s2mpu12, u8 *ibi_src)
{
	int ret;
	u8 state = ibi_src[0];

	if (state & S2MPU12_IBI0_CODEC || state & S2MPU12_IBI0_PMIC_M) {
		ret = s2mpu12_bulk_read(s2mpu12->pmic, S2MPU12_PMIC_INT1,
					S2MPU12_NUM_IRQ_PMIC_REGS,
					&irq_reg[PMIC_INT1]);
		s2mpu12_read_codec_irq(s2mpu12);
		if (ret) {
			pr_err("%s:%s Failed to read pmic interrupt: %d\n",
				MFD_DEV_NAME, __func__, ret);
			return 1;
		}
	}

	return 0;
}

static void s2mpu12_read_vgpio_monitor(struct s2mpu12_dev *s2mpu12, u8 *ibi_src)
{
	int i;
	u32 val;

	val = readl(s2mpu12->mem_base);

	for (i = 0; i < S2MPU12_IBI_CNT; i++) {
		ibi_src[i] = val & 0xFF;
		val = (val >> 8);
	}
}

static irqreturn_t s2mpu12_irq_thread(int irq, void *data)
{
	struct s2mpu12_dev *s2mpu12 = data;
	u8 ibi_src[S2MPU12_IBI_CNT] = {0};
	int ret;

	/* Read VGPIO_RX_MONITOR */
	s2mpu12_read_vgpio_monitor(s2mpu12, ibi_src);

	/* Not ours. Tell the core, so that a stuck line gets switched off */
	if (!(ibi_src[0] & (S2MPU12_IBI0_CODEC | S2MPU12_IBI0_PMIC_M)))
		return IRQ_NONE;

	/* Check IBI source */
	ret = s2mpu12_check_ibi_source(s2mpu12, ibi_src);
	if (ret)
		return IRQ_NONE;

	/* notify IBI source */
	ret = s2mpu12_ibi_notifier(s2mpu12, ibi_src);
	if (ret)
		return IRQ_NONE;

	return IRQ_HANDLED;
}

static int s2mpu12_set_wqueue(struct s2mpu12_dev *s2mpu12)
{
	s2mpu12->irq_wqueue = create_singlethread_workqueue("s2mpu12-wqueue");
	if (!s2mpu12->irq_wqueue) {
		pr_err("%s: fail to create workqueue\n", __func__);
		return -ENOMEM;
	}

	INIT_DELAYED_WORK(&s2mpu12->irq_work, s2mpu12_irq_work_func);

	return 0;
}

static int s2mpu12_set_vgpio_monitor(struct s2mpu12_dev *s2mpu12)
{
	s2mpu12->mem_base = ioremap(VGPIO_I3C_BASE + VGPIO_MONITOR_ADDR, SZ_32);
	if (s2mpu12->mem_base == NULL) {
		pr_err("%s: fail to map the register\n", __func__);
		return -ENOMEM;
	}

	return 0;
}

int s2mpu12_irq_init(struct s2mpu12_dev *s2mpu12)
{
	int i, ret, cur_irq;
	u8 i2c_data;

	mutex_init(&s2mpu12->irqlock);

	/* Set VGPIO monitor */
	ret = s2mpu12_set_vgpio_monitor(s2mpu12);
	if (ret)
		return ret;

	/* Set workqueue */
	ret = s2mpu12_set_wqueue(s2mpu12);
	if (ret)
		goto err_unmap;

	/* Mask individual interrupt sources */
	for (i = 0; i < S2MPU12_IRQ_GROUP_NR; i++) {
		struct i2c_client *i2c;

		s2mpu12->irq_masks_cur[i] = 0xff;
		s2mpu12->irq_masks_cache[i] = 0xff;

		i2c = get_i2c(s2mpu12, i);

		if (IS_ERR_OR_NULL(i2c))
			continue;
		if (s2mpu12_mask_reg[i] == S2MPU12_REG_INVALID)
			continue;

		s2mpu12_write_reg(i2c, s2mpu12_mask_reg[i], 0xff);
	}

	/* Register with genirq */
	for (i = 0; i < S2MPU12_IRQ_NR; i++) {
		cur_irq = i + s2mpu12->irq_base;
		irq_set_chip_data(cur_irq, s2mpu12);
		irq_set_chip_and_handler(cur_irq, &s2mpu12_irq_chip,
					 handle_level_irq);
		irq_set_nested_thread(cur_irq, 1);
		irq_set_noprobe(cur_irq);
	}

	/* Mask s2mpu12 interrupt */
	s2mpu12_write_reg(s2mpu12->i2c, S2MPU12_PMIC_IRQM, 0xff);

	/* Unmask s2mpu12 interrupt */
	ret = s2mpu12_read_reg(s2mpu12->i2c, S2MPU12_PMIC_IRQM, &i2c_data);
	if (ret) {
		pr_err("%s: %s fail to read intsrc mask reg\n",
		       MFD_DEV_NAME, __func__);
		goto err_wqueue;
	}
	i2c_data &= ~(S2MPU12_IRQSRC_PMIC);
	s2mpu12_write_reg(s2mpu12->i2c, S2MPU12_PMIC_IRQM, i2c_data);

	pr_info("%s:%s s2mpu12_PMIC_IRQM=0x%02x\n",
		MFD_DEV_NAME, __func__, i2c_data);

	/* register irq to gic */
	s2mpu12->irq = irq_of_parse_and_map(s2mpu12->dev->of_node, 0);
	if (!s2mpu12->irq) {
		dev_err(s2mpu12->dev, "No interrupt in the device tree\n");
		ret = -EINVAL;
		goto err_wqueue;
	}
	ret = request_threaded_irq(s2mpu12->irq, NULL, s2mpu12_irq_thread,
				   IRQF_ONESHOT, "s2mpu12-irq", s2mpu12);

	if (ret) {
		dev_err(s2mpu12->dev, "Failed to request IRQ %d: %d\n",
			s2mpu12->irq, ret);
		s2mpu12->irq = 0;
		goto err_wqueue;
	}

	return 0;

err_wqueue:
	destroy_workqueue(s2mpu12->irq_wqueue);
err_unmap:
	iounmap(s2mpu12->mem_base);
	return ret;
}

void s2mpu12_irq_exit(struct s2mpu12_dev *s2mpu12)
{
	if (s2mpu12->irq)
		free_irq(s2mpu12->irq, s2mpu12);

	cancel_delayed_work_sync(&s2mpu12->irq_work);
	destroy_workqueue(s2mpu12->irq_wqueue);
	iounmap(s2mpu12->mem_base);
}
