// SPDX-License-Identifier: GPL-2.0
// SPDX-FileCopyrightText: The LineageOS Project
/*
 * Calibration of the Galaxy A13's GalaxyCore cameras (GC08A3, GC02M1, GC5035)
 *
 * These cameras have no EEPROM. The factory wrote their calibration into the
 * one-time memory (OTP) of the sensor chip. How to read it comes from Samsung's
 * 4.19 source for the SM-A135F (vendor/mcd_v2/is-sec-define.c); what to do with
 * the result follows Samsung's 5.10 driver, e.g. is_sec_readcal_otprom_hi1336().
 *
 * The three chips only differ in how one byte is fetched and where the data
 * starts, so there is one reader and a description for each of them.
 */

#include <linux/bitops.h>
#include <linux/delay.h>
#include <linux/i2c.h>
#include <linux/iopoll.h>
#include <linux/log2.h>

#include "is-core.h"
#include "is-device-sensor-peri.h"
#include "is-helper-i2c.h"
#include "is-sec-define.h"
#include "is-vender-specific.h"
#include "is-vender-caminfo.h"
#include "is-otprom-a13.h"

#define OTP_BANKS	5
#define OTP_STEP	8	/* the address counts bits, one read gives 8 of them */

struct a13_otp {
	const char	*name;
	const u32	*global, *init;
	u32		n_global, n_init;
	unsigned int	settle_ms;
	int		(*fetch)(struct i2c_client *client, u16 addr, u8 *val);
	u16		bank_addr;		/* which copy is valid; 0: only one */
	u16		start[OTP_BANKS];
	size_t		size;
};

static int gc08a3_fetch(struct i2c_client *client, u16 addr, u8 *val)
{
	int ret;

	ret = is_sensor_write8(client, 0x0a69, addr >> 8);
	if (!ret)
		ret = is_sensor_write8(client, 0x0a6a, addr & 0xff);
	if (!ret)
		ret = is_sensor_write8(client, 0x0313, BIT(5));	/* read one byte */
	if (!ret)
		ret = is_sensor_read8(client, 0x0a6c, val);

	return ret;
}

static int gc02m1_fetch(struct i2c_client *client, u16 addr, u8 *val)
{
	int ret;

	ret = is_sensor_addr8_write8(client, GC02M1_OTP_PAGE_ADDR, GC02M1_OTP_PAGE);
	if (!ret)
		ret = is_sensor_addr8_write8(client, GC02M1_OTP_ACCESS_ADDR, addr & 0xff);
	if (!ret)
		ret = is_sensor_addr8_write8(client, GC02M1_OTP_MODE_ADDR, 0x34);
	if (!ret)
		ret = is_sensor_addr8_read8(client, GC02M1_OTP_READ_ADDR, val);

	return ret;
}

static int gc5035_fetch(struct i2c_client *client, u16 addr, u8 *val)
{
	u8 state = 0;
	int ret, err;

	ret = is_sensor_addr8_write8(client, GC5035_OTP_PAGE_ADDR, GC5035_OTP_PAGE);
	if (!ret)
		ret = is_sensor_addr8_write8(client, GC5035_OTP_ACCESS_ADDR_HIGH, (addr >> 8) & 0x1f);
	if (!ret)
		ret = is_sensor_addr8_write8(client, GC5035_OTP_ACCESS_ADDR_LOW, addr & 0xff);
	if (!ret)
		ret = is_sensor_addr8_write8(client, GC5035_OTP_MODE_ADDR, 0x20);
	if (ret)
		return ret;

	/* bit 1: still reading, bit 0: the address was refused */
	ret = read_poll_timeout(is_sensor_addr8_read8, err, err || !(state & BIT(1)),
				1000, 10000, false, client, GC5035_OTP_BUSY_ADDR, &state);
	if (ret || err)
		return ret ? ret : err;
	if (state & BIT(0))
		return -EIO;

	return is_sensor_addr8_read8(client, GC5035_OTP_READ_ADDR, val);
}

#define OTP_TABLES(chip)					\
	.name		= #chip,				\
	.global		= otp_##chip##_global,			\
	.n_global	= ARRAY_SIZE(otp_##chip##_global),	\
	.init		= otp_##chip##_init,			\
	.n_init		= ARRAY_SIZE(otp_##chip##_init),	\
	.fetch		= chip##_fetch

static const struct a13_otp otp_gc08a3 = {
	OTP_TABLES(gc08a3),
	.settle_ms	= 10,
	.bank_addr	= 0x15a0,
	.start		= { 0x15c0, 0x38e0, 0x5c00, 0x7f20, 0xa240 },
	.size		= (0x38bf - 0x15c0 + 1) / OTP_STEP,
};

static const struct a13_otp otp_gc02m1 = {
	OTP_TABLES(gc02m1),
	.start		= { 0x0078 },
	.size		= (0x00ff - 0x0078 + 1) / OTP_STEP,
};

static const struct a13_otp otp_gc5035 = {
	OTP_TABLES(gc5035),
	.bank_addr	= 0x1000,
	.start		= { 0x1020, 0x17c0 },
	.size		= (0x179f - 0x1020 + 1) / OTP_STEP,
};

/*
 * The factory can write the data again into the next free bank, and sets one
 * more bit in the bank byte each time: 0x01, 0x03, 0x07 ...
 */
static int a13_otp_start(const struct a13_otp *otp, struct i2c_client *client, u16 *start)
{
	u8 banks = BIT(0);
	unsigned int last = 0;
	int ret;

	if (otp->bank_addr) {
		ret = otp->fetch(client, otp->bank_addr, &banks);
		if (ret)
			return ret;
	}

	if (is_power_of_2(banks + 1) && banks)
		last = fls(banks) - 1;
	if (last >= OTP_BANKS || !otp->start[last]) {
		warn("%s: unexpected OTP bank byte %#x, using the first bank", otp->name, banks);
		last = 0;
	}

	*start = otp->start[last];
	info("%s: OTP bank %u, data at %#x\n", otp->name, last + 1, *start);

	return 0;
}

static int a13_otp_read(const struct a13_otp *otp, struct i2c_client *client, u16 start, char *buf)
{
	size_t i;
	int ret;

	for (i = 0; i < otp->size; i++) {
		ret = otp->fetch(client, start + i * OTP_STEP, &buf[i]);
		if (ret) {
			err("%s: OTP byte %zu of %zu failed (%d)", otp->name, i, otp->size, ret);
			return ret;
		}
	}

	return 0;
}

int is_sec_readcal_otprom_a13(int sensor_id, int rom_id, struct is_rom_info *finfo,
			      char *buf, int position)
{
	struct is_core *core = is_get_is_core();
	struct is_vender_specific *specific = core->vender.private_data;
	struct i2c_client *client = specific->rom_client[rom_id];
	const struct a13_otp *otp;
	char *unchanged = NULL;
	int ret, try;
	u16 start;

	switch (sensor_id) {
	case SENSOR_NAME_GC08A3:
		otp = &otp_gc08a3;
		break;
	case SENSOR_NAME_GC02M1:
		otp = &otp_gc02m1;
		break;
	case SENSOR_NAME_GC5035:
		otp = &otp_gc5035;
		break;
	default:
		return -EINVAL;
	}

	if (!client || !buf || !finfo) {
		err("%s: ROM %d is not set up", otp->name, rom_id);
		return -ENODEV;
	}

	info("Camera: read cal data from the OTP of %s (rom_id:%d)\n", otp->name, rom_id);

	/* a camera that is in use has its basic settings already */
	if (!is_vendor_check_camera_running(finfo->rom_power_position)) {
		ret = is_sec_set_registers(client, otp->global, otp->n_global, position);
		if (ret)
			return ret;
	}

	ret = is_sec_set_registers(client, otp->init, otp->n_init, position);
	if (ret)
		return ret;

	if (otp->settle_ms)
		msleep(otp->settle_ms);

	ret = a13_otp_start(otp, client, &start);
	if (ret)
		return ret;

	for (try = 0; try <= IS_CAL_RETRY_CNT; try++) {
		ret = a13_otp_read(otp, client, start, buf);
		if (ret)
			continue;

		is_sec_parse_rom_info(finfo, buf, rom_id);
		if (is_sec_check_cal_crc32(buf, rom_id))
			break;

		err("%s: wrong OTP checksum, try %d", otp->name, try + 1);
		ret = -EBADMSG;
	}
	if (ret)
		return ret;

	is_sec_check_module_state(finfo);

	/* the camera service converts the data in buf later; keep a copy as it was read */
	if (is_need_use_standard_cal(rom_id)) {
		is_sec_get_cal_buf_rom_data(&unchanged, rom_id);
		if (unchanged)
			memcpy(unchanged, buf, otp->size);
	}

	return 0;
}
