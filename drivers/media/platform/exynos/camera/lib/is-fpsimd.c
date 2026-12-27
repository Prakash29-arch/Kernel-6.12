// SPDX-License-Identifier: GPL-2.0
// SPDX-FileCopyrightText: The LineageOS Project
/*
 * FP/SIMD registers for the camera libraries (DDK and RTA)
 *
 * The libraries are ready-made programs that use the vector registers wherever
 * they are called from. The callers in the driver put their calls between
 * is_fpsimd_get_*() and is_fpsimd_put_*(), as in Samsung's driver.
 *
 * In a task the kernel's own kernel_neon_begin() does the work. Since 6.8 it
 * keeps the registers of a task over a sleep, which the libraries need: they
 * write to the image sensor over I2C in the middle of a frame. In an interrupt,
 * or with interrupts off, the registers are saved to memory and put back, so
 * nobody else can notice that they were used.
 *
 * What was done is kept in the caller's own stack frame (is-hw.h), so there is
 * no table that two tasks or two CPUs could mix up.
 */

#include <linux/interrupt.h>
#include <linux/percpu.h>
#include <asm/neon.h>

#include "is-hw.h"
#include "is-config.h"

#if defined(ENABLE_FPSIMD_FOR_USER)
void is_fpsimd_enter(struct is_fpsimd_ctx *ctx)
{
	if (!in_task() || irqs_disabled()) {
		ctx->how = IS_FPSIMD_SAVED;
		is_fpsimd_save_state(&ctx->state);
	} else if (test_thread_flag(TIF_KERNEL_FPSTATE)) {
		/*
		 * A library called the driver and the driver calls a library
		 * again. The outer call owns the registers, and a function call
		 * may change the ones that the ABI does not keep.
		 */
		ctx->how = IS_FPSIMD_INNER;
	} else {
		ctx->how = IS_FPSIMD_TASK;
		kernel_neon_begin();
	}
}

void is_fpsimd_exit(struct is_fpsimd_ctx *ctx)
{
	switch (ctx->how) {
	case IS_FPSIMD_SAVED:
		is_fpsimd_load_state(&ctx->state);
		break;
	case IS_FPSIMD_TASK:
		kernel_neon_end();
		break;
	case IS_FPSIMD_INNER:
		break;
	}
}

/*
 * The interrupt handlers save and restore in two separate functions. One entry
 * per level is enough: a soft interrupt, a hard interrupt on top of it.
 */
struct is_fpsimd_irq {
	struct is_fpsimd_ctx	ctx[2];
};
static DEFINE_PER_CPU(struct is_fpsimd_irq, is_fpsimd_irq);

void is_fpsimd_get_isr(void)
{
	/* a task could move to another CPU before is_fpsimd_put_isr() */
	WARN_ON_ONCE(in_task() && preemptible());

	is_fpsimd_enter(&this_cpu_ptr(&is_fpsimd_irq)->ctx[in_hardirq() ? 1 : 0]);
}

void is_fpsimd_put_isr(void)
{
	is_fpsimd_exit(&this_cpu_ptr(&is_fpsimd_irq)->ctx[in_hardirq() ? 1 : 0]);
}

void is_fpsimd_set_task_using(struct task_struct *t)
{
	/* nothing to prepare: kernel_neon_begin() works in every task */
}
#endif
