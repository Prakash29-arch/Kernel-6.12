#include <linux/input/input_booster.h>
#include <linux/cpufreq.h>
#include <linux/sched.h>
#include <linux/ems.h>
#include <linux/pm_qos.h>
#include <linux/syscalls.h>
#include <linux/module.h>
#include <soc/samsung/exynos_pm_qos.h>
#include <soc/samsung/exynos-ufcc.h>

struct exynos_pm_qos_request mif_qos;
struct exynos_pm_qos_request int_qos;

/*
 * The A13 boost table (a13_eur_open_w00_r0x.dts) also asks for "hmp" (an
 * EMS boost) and "ucc" (user C-state control: keep cores out of deep idle)
 * on every key, touch and pen event. The A14 backend this tree inherited
 * silently ignored both; the A13's own 4.19 driver honoured them. They are
 * released together with the rest of the boost, so nothing is held.
 */
static struct emstune_mode_request emstune_req_input;
static struct ucc_req ucc_req_input = { .name = "input_booster", };
static bool emstune_req_added;

/* what is currently requested, all under input_lock */
static int cur_hmp_level;
static int cur_ucc_value;

static DEFINE_MUTEX(input_lock);

/* pass the level the table asks for, not the EMS "boost-level" (2) */
static void ib_update_hmp(int level)
{
	mutex_lock(&input_lock);
	if (emstune_req_added && cur_hmp_level != level) {
		emstune_update_request(&emstune_req_input, level);
		cur_hmp_level = level;
	}
	mutex_unlock(&input_lock);
}

static void ib_update_ucc(int value)
{
	mutex_lock(&input_lock);
	if (cur_ucc_value != value) {
		if (value <= 0)
			ucc_remove_request(&ucc_req_input);
		else if (cur_ucc_value > 0)
			ucc_update_request(&ucc_req_input, value);
		else
			ucc_add_request(&ucc_req_input, value);
		cur_ucc_value = value;
	}
	mutex_unlock(&input_lock);
}

void ib_set_booster(long *qos_values)
{
	int res_type = 0;
	int cur_res_idx;
	long value = -1;

	for (res_type = 0; res_type < allowed_res_count; res_type++) {

		cur_res_idx = allowed_resources[res_type];
		value = qos_values[cur_res_idx];
		if (value <= 0)
			continue;

		switch (cur_res_idx) {
		case CLUSTER1:
			mutex_lock(&input_lock);
			ufc_update_request(UFC_INPUT, PM_QOS_MIN_LIMIT, value);
			mutex_unlock(&input_lock);
			break;
		case MIF:
			exynos_pm_qos_update_request(&mif_qos, value);
			break;
		case INT:
			exynos_pm_qos_update_request(&int_qos, value);
			break;
		case HMPBOOST:
			ib_update_hmp(value);
			break;
		case UCC:
			ib_update_ucc(value);
			break;
		default:
			break;
		}
	}
}

void ib_release_booster(long *rel_flags)
{
	int res_type = 0;
	int cur_res_idx;
	long flag = -1;

	for (res_type = 0; res_type < allowed_res_count; res_type++) {

		cur_res_idx = allowed_resources[res_type];
		flag = rel_flags[cur_res_idx];

		if (flag <= 0)
			continue;

		switch (cur_res_idx) {
		case CLUSTER1:
			ufc_update_request(UFC_INPUT, PM_QOS_MIN_LIMIT, release_val[CLUSTER1]);
			break;
		case MIF:
			exynos_pm_qos_update_request(&mif_qos, release_val[MIF]);
			break;
		case INT:
			exynos_pm_qos_update_request(&int_qos, release_val[INT]);
			break;
		case HMPBOOST:
			ib_update_hmp(release_val[HMPBOOST]);
			break;
		case UCC:
			ib_update_ucc(release_val[UCC]);
			break;
		default:
			break;
		}
	}
}

int input_booster_init_vendor(void)
{
	int res_type = 0;
	for (res_type = 0; res_type < allowed_res_count; res_type++) {
		switch (allowed_resources[res_type]) {
		case MIF:
			exynos_pm_qos_add_request(&mif_qos,
				PM_QOS_BUS_THROUGHPUT, PM_QOS_BUS_THROUGHPUT_DEFAULT_VALUE);
			break;
		case INT:
			exynos_pm_qos_add_request(&int_qos,
				PM_QOS_DEVICE_THROUGHPUT, PM_QOS_DEVICE_THROUGHPUT_DEFAULT_VALUE);
			break;
		case HMPBOOST:
			if (!emstune_req_added) {
				emstune_add_request(&emstune_req_input);
				/* stays false if EMS wasn't ready to take it */
				emstune_req_added =
					dev_pm_qos_request_active(&emstune_req_input.dev_req);
			}
			break;
		default:
			break;
		}
	}

	return 1;
}

void input_booster_exit_vendor(void)
{
	int res_type = 0;

	for (res_type = 0; res_type < allowed_res_count; res_type++) {
		switch (allowed_resources[res_type]) {
		case MIF:
			exynos_pm_qos_remove_request(&mif_qos);
			break;
		case INT:
			exynos_pm_qos_remove_request(&int_qos);
			break;
		case HMPBOOST:
			mutex_lock(&input_lock);
			if (emstune_req_added) {
				emstune_remove_request(&emstune_req_input);
				emstune_req_added = false;
				cur_hmp_level = 0;
			}
			mutex_unlock(&input_lock);
			break;
		case UCC:
			ib_update_ucc(0);
			break;
		default:
			break;
		}
	}
}
