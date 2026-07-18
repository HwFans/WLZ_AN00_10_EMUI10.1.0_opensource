/*
 * npu_dpm.c
 *
 * about npu dpm
 *
 * Copyright (c) 2012-2019 Huawei Technologies Co., Ltd.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 */
#include "npu_dpm.h"

#include <dpm_hwmon.h>
#include <asm/compiler.h>
#include <linux/compiler.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/uaccess.h>
#include <linux/errno.h>
#include <linux/mutex.h>
#include <linux/delay.h>
#include <linux/of_address.h>
#include <linux/of_device.h>
#include <linux/semaphore.h>
#include <linux/version.h>
#include <linux/clk.h>
#include <linux/time.h>

#include "soc_acpu_baseaddr_interface.h"
#include "npu_log.h"
#include "npu_common.h"

void __iomem *npu_base_vir_addr = NULL;
void __iomem *npu_dpm_base_vir_addr = NULL;
unsigned int dpm_npu_states = 0;
static struct hrtimer dpm_hrtimer;

static void npu_clk_open(void)
{
	unsigned int val;

	if (npu_base_vir_addr == NULL) {
		NPU_DRV_ERR("%s failed: npu_base_vir_addr is null\n", __func__);
		return;
	}

	val = DPM_CLK_VAL;
	writel(val, AICORE_CLK_EN_ADDR(npu_base_vir_addr));
	NPU_DRV_WARN("%s npu_base_vir_addr value to write = 0x%x\n", __func__, val);
	udelay(DPM_CLK_SLEEP_TIME);

	val = (unsigned int)readl(AICORE_CLK_STAT_ADDR(npu_base_vir_addr));
	udelay(DPM_CLK_SLEEP_TIME);
	NPU_DRV_WARN("%s value read = 0x%x\n", __func__, val);
	if (DPM_CHk_CLK(val))
		NPU_DRV_ERR("%s npu clk set fail val = %d\n", __func__, val);
}

static void npu_clk_close(void)
{
	unsigned int val;

	if (npu_base_vir_addr == NULL) {
		NPU_DRV_ERR("npu_base_vir_addr is null\n");
		return;
	}

	/* module clk off */
	val = DPM_CLK_VAL;
	writel(val, AICORE_CLK_DIS_ADDR(npu_base_vir_addr));
	NPU_DRV_WARN("val to write = ox%x\n", val);
	udelay(DPM_CLK_SLEEP_TIME);

	val = (unsigned int)readl(AICORE_CLK_STAT_ADDR(npu_base_vir_addr));
	NPU_DRV_WARN("%s value read = 0x%x\n", __func__, val);
	udelay(DPM_CLK_SLEEP_TIME);
}

static void npu_dpm_enable(void)
{
	if (npu_base_vir_addr == NULL) {
		npu_base_vir_addr = ioremap(SOC_ACPU_npu_crg_BASE_ADDR, SOC_NPU_CRG_SIZE);
		if (npu_base_vir_addr == NULL) {
			NPU_DRV_ERR("ioremap SOC_ACPU_NPU_CRG_BASE fail\n");
			return;
		}
	}

	if (npu_dpm_base_vir_addr == NULL) {
		npu_dpm_base_vir_addr = ioremap(SOC_ACPU_npu_dpm_BASE_ADDR, SOC_NPU_DPM_SIZE);
		if (npu_dpm_base_vir_addr == NULL) {
			iounmap(npu_base_vir_addr);
			npu_base_vir_addr = NULL;
			NPU_DRV_ERR("ioremap SOC_ACPU_DPM_NPU_BASE fail\n");
			return;
		}
	}

	writel(DPM_ENABLE_VAL, npu_base_vir_addr + DPM_UNSET_OFFSET);
	npu_clk_open();
	NPU_DRV_WARN("%s [%d]\n", __func__, __LINE__);
	dpm_monitor_enable(npu_dpm_base_vir_addr, AICORE_DPMONITOR_SIGNAL_MODE);
	NPU_DRV_WARN("%s [%d]\n", __func__, __LINE__);

	return;
} /* lint -restore */

static void npu_dpm_disable(void)
{
	if (npu_dpm_base_vir_addr != NULL)
		dpm_monitor_disable(npu_dpm_base_vir_addr);

	npu_clk_close();

	if (npu_dpm_base_vir_addr != NULL) {
		iounmap(npu_dpm_base_vir_addr);
		npu_dpm_base_vir_addr = NULL;
	}

	if (npu_base_vir_addr != NULL) {
		iounmap(npu_base_vir_addr);
		npu_base_vir_addr = NULL;
	}

	return;
} /* lint -restore*/


int npu_dpm_fitting_coff(void);
int npu_dpm_update_counter(void);

struct dpm_hwmon_ops npu_dpm_ops = {
	.name = "dpm_npu",
	.dpm_cnt_len = DPM_TABLE_LEN,
	.dpm_fit_len = DPM_TABLE_LEN,
	.hi_dpm_fitting_coff = npu_dpm_fitting_coff,
	.hi_dpm_update_counter = npu_dpm_update_counter,
};

int npu_dpm_fitting_coff(void)
{
	int len;

	if (npu_dpm_ops.dpm_fitting_table == NULL)
		return 0;

	for (len = 0; len < DPM_TABLE_LEN; len++)
		npu_dpm_ops.dpm_fitting_table[len] = 1;
	return len;
}

int npu_dpm_update_counter(void)
{
	unsigned int i;
	unsigned int j = 0;
	unsigned int val;
	struct devdrv_dev_ctx *cur_dev_ctx = NULL;

	// if power is off, direct return
	if (dpm_npu_states == 0)
		return 0;

	// if dpm_report_enabled is false, direct return
	if (dpm_report_enabled == false)
		return 0;

	if (npu_dpm_base_vir_addr == NULL)
		return 0;

	if (npu_dpm_ops.dpm_counter_table == NULL)
		return 0;

	cur_dev_ctx = get_dev_ctx_by_id(0);
	if (cur_dev_ctx == NULL) {
		NPU_DRV_ERR("get current device failed");
		return -1;
	}

	if (atomic_cmpxchg(&cur_dev_ctx->power_access, 1, 0) == 0) {
		/* low normal high voltage 0-15 */
		writel(0x1, DPMONITOR_SOFT_SAMPLE_PULSE_ADDR(npu_dpm_base_vir_addr));
		udelay(1);
		/* low/normal/high voltage for counter SUM */
		for (i = 0; i < DPM_DVFS_REG_NUM; i++) {
			val = (unsigned int)readl(DPMONITOR_LOW_LOAD0_ADDR(npu_dpm_base_vir_addr + DPM_REG_BASE_OFFSET * i));
			npu_dpm_ops.dpm_counter_table[j++] += val;
		}
	} else {
		NPU_DRV_ERR("npu is not power up\n");
	}

	return j;
}

static enum hrtimer_restart hisi_dpm_hrtimer_func(struct hrtimer *timer)
{
	ktime_t period;

	npu_dpm_update_counter();

	period = ktime_set(1, 0);
	hrtimer_start(&dpm_hrtimer, period, HRTIMER_MODE_REL);
	return HRTIMER_NORESTART;
}
// npu powerup
void npu_dpm_init(void)
{
	ktime_t period;
	npu_dpm_enable();

	/* dpm hrtimer initialize */
	hrtimer_init(&dpm_hrtimer, CLOCK_MONOTONIC, HRTIMER_MODE_REL);
	dpm_hrtimer.function = hisi_dpm_hrtimer_func;
	period = ktime_set(1, 0);
	hrtimer_start(&dpm_hrtimer, period, HRTIMER_MODE_REL);  // for test, not start timer

	dpm_npu_states = 1;
	NPU_DRV_INFO("dpm init success\n");
}

// npu powerdown
void npu_dpm_exit(void)
{
	/* cancel dpm timer */
	hrtimer_cancel(&dpm_hrtimer);

	npu_dpm_disable();
	dpm_npu_states = 0;
	NPU_DRV_WARN("[dpm_npu]dpm_npu is successfully deinitialized\n");
}

static int __init dpm_npu_init(void)
{
	return dpm_hwmon_register(&npu_dpm_ops);
}
module_init(dpm_npu_init);

static void __exit dpm_npu_exit(void)
{
	dpm_hwmon_unregister(&npu_dpm_ops);
}
module_exit(dpm_npu_exit);

MODULE_LICENSE("GPL");
MODULE_AUTHOR("Huawei Tech. Co., Ltd");
MODULE_DESCRIPTION("DPM");
MODULE_VERSION("V1.0");

