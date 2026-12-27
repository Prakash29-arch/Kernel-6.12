// SPDX-License-Identifier: GPL-2.0
// SPDX-FileCopyrightText: The LineageOS Project
/*
 * Writeback of the oldest pages without being asked, for the A18's zram
 *
 * The A18's driver writes back what Android names with process_madvise(). The
 * A13's One UI has that switched off: the driver of its own kernel keeps a list
 * of the stored pages, oldest first, and moves the oldest ones to the RAM Plus
 * file by itself. This file does the same with the A18's writeback: same list,
 * same thresholds and same module parameter as in the A13's kernel.
 */

#include <linux/blkdev.h>
#include <linux/freezer.h>
#include <linux/kthread.h>
#include <linux/memcontrol.h>
#include <linux/module.h>
#include <linux/sec_mm.h>

#include "zram_drv.h"

#define ZRAM_WBD_INTERVAL	(10 * HZ)
#define ZRAM_WBD_BATCH		2048
/* the list may use 3/10 of the file, the rest is for process_madvise() */
#define LRU_LIMIT_RATIO		3
/* a memory cgroup with this swappiness stays out of the list */
#define NON_LRU_SWAPPINESS	99

static int zram_balance_ratio = 25;	/* nand writeback ratio */
module_param(zram_balance_ratio, int, 0644);

/* call with the slot locked */
void zram_lru_add(struct zram *zram, u32 index, struct page *page, bool oldest)
{
	struct list_head *entry = &zram->table[index].lru;
	struct mem_cgroup *memcg = page ? folio_memcg(page_folio(page)) : NULL;
	unsigned long flags;

	if (memcg && memcg->swappiness == NON_LRU_SWAPPINESS)
		return;

	spin_lock_irqsave(&zram->lru_lock, flags);
	if (list_empty(entry)) {
		if (oldest)
			list_add(entry, &zram->lru_list);
		else
			list_add_tail(entry, &zram->lru_list);
		atomic64_inc(&zram->stats.lru_pages);
	}
	spin_unlock_irqrestore(&zram->lru_lock, flags);
}

/* call with the slot locked */
void zram_lru_del(struct zram *zram, u32 index)
{
	struct list_head *entry = &zram->table[index].lru;
	unsigned long flags;

	spin_lock_irqsave(&zram->lru_lock, flags);
	if (!list_empty(entry)) {
		list_del_init(entry);
		atomic64_dec(&zram->stats.lru_pages);
	}
	spin_unlock_irqrestore(&zram->lru_lock, flags);
}

static bool zram_lru_should_write(struct zram *zram, unsigned long pages,
				  bool trigger)
{
	unsigned long stored = atomic64_read(&zram->stats.lru_pages);
	unsigned long written = atomic64_read(&zram->stats.bd_objcnt);
	int margin = max(1, zram_balance_ratio / 10);
	int ratio = zram_balance_ratio + (trigger ? -margin : margin);

	/* not while an app starts */
	if (am_app_launch)
		return false;

	if (pages >= CONFIG_ZRAM_LRU_WRITEBACK_LIMIT)
		return false;

	if (atomic64_read(&zram->stats.bd_count) + NR_ZWBS >
	    zram->nr_pages / 10 * LRU_LIMIT_RATIO)
		return false;

	if ((stored << PAGE_SHIFT) < min_t(u64, zram->disksize / 4, SZ_1G))
		return false;

	return written * 100 / stored <= ratio;
}

void zram_lru_wakeup(struct zram *zram)
{
	static unsigned long next = INITIAL_JIFFIES;

	if (!READ_ONCE(zram->wbd) || READ_ONCE(zram->wbd_running) ||
	    time_is_after_jiffies(READ_ONCE(next)))
		return;
	if (!zram_lru_should_write(zram, 0, true) || !zram_wb_available(zram))
		return;

	WRITE_ONCE(next, jiffies + ZRAM_WBD_INTERVAL);
	WRITE_ONCE(zram->wbd_running, true);
	wake_up(&zram->wbd_wait);
}

static unsigned long zram_lru_collect(struct zram *zram, struct list_head *list)
{
	unsigned long nr;

	for (nr = 0; nr < ZRAM_WBD_BATCH; nr++) {
		struct zram_table_entry *entry;

		/* a page that can't be written now gets its next turn at the end */
		spin_lock_irq(&zram->lru_lock);
		entry = list_first_entry_or_null(&zram->lru_list,
						 struct zram_table_entry, lru);
		if (entry)
			list_move_tail(&entry->lru, &zram->lru_list);
		spin_unlock_irq(&zram->lru_lock);
		if (!entry)
			break;

		zram_request_writeback(zram, list, entry - zram->table);
		cond_resched();
	}

	return nr;
}

static int zram_wbd(void *data)
{
	struct zram *zram = data;

	set_freezable();

	while (!kthread_should_stop()) {
		unsigned long pages = 0;

		wait_event_freezable(zram->wbd_wait,
				     READ_ONCE(zram->wbd_running) ||
				     kthread_should_stop());

		while (!kthread_should_stop() &&
		       zram_lru_should_write(zram, pages, false)) {
			LIST_HEAD(list);
			unsigned long nr = zram_lru_collect(zram, &list);

			if (!nr || zram_writeback_list(zram, &list))
				break;
			pages += nr;
			try_to_freeze();
		}

		WRITE_ONCE(zram->wbd_running, false);
		if (pages)
			pr_info("zram: %s done\n", __func__);
	}

	return 0;
}

int zram_lru_start(struct zram *zram)
{
	struct task_struct *wbd;

	zram->wbd_running = false;
	wbd = kthread_run(zram_wbd, zram, "%s_wbd", zram->disk->disk_name);
	if (IS_ERR(wbd))
		return PTR_ERR(wbd);

	WRITE_ONCE(zram->wbd, wbd);
	return 0;
}

void zram_lru_stop(struct zram *zram)
{
	struct task_struct *wbd = zram->wbd;

	if (!wbd)
		return;

	WRITE_ONCE(zram->wbd, NULL);
	kthread_stop(wbd);
}
