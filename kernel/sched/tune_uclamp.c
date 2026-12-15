// SPDX-License-Identifier: GPL-2.0
/*
 * Bridge legacy /dev/stune (schedtune) cgroup controller to UClamp so ROMs
 * whose task_profiles target schedtune (e.g. first_api_level <= 30) drive
 * UClamp utilization clamping seamlessly without external modules or scripts.
 */

#include <linux/cgroup.h>
#include <linux/err.h>
#include <linux/kernel.h>
#include <linux/printk.h>
#include <linux/rcupdate.h>
#include <linux/slab.h>

#include "sched.h"

struct schedtune_uclamp {
	struct cgroup_subsys_state css;
	int boost;
	unsigned int uclamp_min;
	unsigned int uclamp_max;
	unsigned int default_uclamp_max;
	unsigned int latency_sensitive;
	bool colocate;
	bool sched_boost_no_override;
};

struct stune_uclamp_default {
	const char *name;
	unsigned int min_pct;
	unsigned int max_pct;
	unsigned int latency_sensitive;
};

static const struct stune_uclamp_default stune_defaults[] = {
	{ "top-app",           0, 100, 1 },
	{ "rt",                0, 100, 0 },
	{ "camera-daemon",     0, 100, 1 },
	{ "nnapi-hal",         1, 100, 1 },
	{ "foreground",        0,  80, 0 },
	{ "foreground_window", 0,  80, 0 },
	{ "system",            0, 100, 0 },
	{ "system-background", 0,  50, 0 },
	{ "background",        0,  35, 0 },
	{ "dex2oat",           0,  40, 0 },
};

static bool schedtune_uclamp_initialized __read_mostly;

static struct schedtune_uclamp root_stune_uclamp = {
	.uclamp_min = 0,
	.uclamp_max = SCHED_CAPACITY_SCALE,
	.default_uclamp_max = SCHED_CAPACITY_SCALE,
	.latency_sensitive = 0,
};

static inline struct schedtune_uclamp *
css_st_uclamp(struct cgroup_subsys_state *css)
{
	return css ? container_of(css, struct schedtune_uclamp, css) : NULL;
}

static inline unsigned int pct_to_uclamp(unsigned int pct)
{
	if (pct >= 100)
		return SCHED_CAPACITY_SCALE;

	return DIV_ROUND_CLOSEST(pct * SCHED_CAPACITY_SCALE, 100);
}

/**
 * schedtune_uclamp_task_bounds - query effective min/max clamp from /dev/stune
 * @p: target task
 * @min_val: output minimum utilization clamp
 * @max_val: output maximum utilization clamp
 *
 * Returns true if the task has non-default bounds supplied by the bridged
 * schedtune cgroup controller, false otherwise.
 */
bool schedtune_uclamp_task_bounds(struct task_struct *p,
				  unsigned int *min_val,
				  unsigned int *max_val)
{
	struct cgroup_subsys_state *css;
	struct schedtune_uclamp *st;
	unsigned int lo, hi;

	if (unlikely(!schedtune_uclamp_initialized))
		return false;

	rcu_read_lock();
	css = task_css(p, schedtune_cgrp_id);
	if (!css) {
		rcu_read_unlock();
		return false;
	}

	st = css_st_uclamp(css);
	lo = READ_ONCE(st->uclamp_min);
	hi = READ_ONCE(st->uclamp_max);

	if (st == &root_stune_uclamp && lo == 0 && hi == SCHED_CAPACITY_SCALE) {
		rcu_read_unlock();
		return false;
	}

	*min_val = lo;
	*max_val = hi;
	rcu_read_unlock();

	return true;
}

/**
 * schedtune_uclamp_latency_sensitive - query latency_sensitive from /dev/stune
 * @p: target task
 */
bool schedtune_uclamp_latency_sensitive(struct task_struct *p)
{
	struct cgroup_subsys_state *css;
	unsigned int ls = 0;

	if (unlikely(!schedtune_uclamp_initialized))
		return false;

	rcu_read_lock();
	css = task_css(p, schedtune_cgrp_id);
	if (css)
		ls = READ_ONCE(css_st_uclamp(css)->latency_sensitive);
	rcu_read_unlock();

	return ls != 0;
}

static struct cgroup_subsys_state *
schedtune_uclamp_css_alloc(struct cgroup_subsys_state *parent_css)
{
	struct schedtune_uclamp *st;

	if (!parent_css)
		return &root_stune_uclamp.css;

	st = kzalloc(sizeof(*st), GFP_KERNEL);
	if (!st)
		return ERR_PTR(-ENOMEM);

	st->uclamp_min = 0;
	st->uclamp_max = SCHED_CAPACITY_SCALE;
	st->default_uclamp_max = SCHED_CAPACITY_SCALE;

	return &st->css;
}

static int schedtune_uclamp_css_online(struct cgroup_subsys_state *css)
{
	struct schedtune_uclamp *st = css_st_uclamp(css);
	const char *name;
	size_t i;

	if (!css->parent || !css->cgroup->kn || !css->cgroup->kn->name)
		return 0;

	name = css->cgroup->kn->name;

	for (i = 0; i < ARRAY_SIZE(stune_defaults); i++) {
		const struct stune_uclamp_default *d = &stune_defaults[i];
		unsigned int min_util, max_util;

		if (strcmp(name, d->name))
			continue;

		min_util = pct_to_uclamp(d->min_pct);
		max_util = pct_to_uclamp(d->max_pct);

		st->boost = d->min_pct;
		WRITE_ONCE(st->uclamp_min, min_util);
		WRITE_ONCE(st->uclamp_max, max_util);
		st->default_uclamp_max = max_util;
		WRITE_ONCE(st->latency_sensitive, d->latency_sensitive);

		sched_uclamp_enable();
		pr_info("schedtune_uclamp: %s -> min=%u%% max=%u%% ls=%u\n",
			d->name, d->min_pct, d->max_pct, d->latency_sensitive);
		break;
	}

	return 0;
}

static void schedtune_uclamp_css_free(struct cgroup_subsys_state *css)
{
	if (css != &root_stune_uclamp.css)
		kfree(css_st_uclamp(css));
}

static void schedtune_uclamp_attach(struct cgroup_taskset *tset)
{
	struct task_struct *task;
	struct cgroup_subsys_state *css;

	cgroup_taskset_for_each(task, css, tset)
		uclamp_update_active_task(task);
}

static s64 stune_boost_read(struct cgroup_subsys_state *css,
			    struct cftype *cft)
{
	return css_st_uclamp(css)->boost;
}

static int stune_boost_write(struct cgroup_subsys_state *css,
			     struct cftype *cft, s64 boost)
{
	struct schedtune_uclamp *st = css_st_uclamp(css);
	unsigned int lo, hi;

	if (boost < -100 || boost > 100)
		return -EINVAL;

	sched_uclamp_enable();

	st->boost = boost;
	if (boost >= 0) {
		lo = pct_to_uclamp((unsigned int)boost);
		hi = max(st->default_uclamp_max, lo);
	} else {
		lo = 0;
		hi = pct_to_uclamp((unsigned int)(100 + boost));
	}

	WRITE_ONCE(st->uclamp_min, lo);
	WRITE_ONCE(st->uclamp_max, hi);

	uclamp_update_active_tasks_css(css);

	return 0;
}

static u64 stune_prefer_idle_read(struct cgroup_subsys_state *css,
				  struct cftype *cft)
{
	return READ_ONCE(css_st_uclamp(css)->latency_sensitive);
}

static int stune_prefer_idle_write(struct cgroup_subsys_state *css,
				   struct cftype *cft, u64 val)
{
	if (val > 1)
		return -EINVAL;

	WRITE_ONCE(css_st_uclamp(css)->latency_sensitive, (unsigned int)val);
	return 0;
}

static u64 stune_colocate_read(struct cgroup_subsys_state *css,
			       struct cftype *cft)
{
	return css_st_uclamp(css)->colocate;
}

static int stune_colocate_write(struct cgroup_subsys_state *css,
				struct cftype *cft, u64 val)
{
	if (val > 1)
		return -EINVAL;

	css_st_uclamp(css)->colocate = !!val;
	return 0;
}

static u64 stune_no_override_read(struct cgroup_subsys_state *css,
				  struct cftype *cft)
{
	return css_st_uclamp(css)->sched_boost_no_override;
}

static int stune_no_override_write(struct cgroup_subsys_state *css,
				   struct cftype *cft, u64 val)
{
	if (val > 1)
		return -EINVAL;

	css_st_uclamp(css)->sched_boost_no_override = !!val;
	return 0;
}

static struct cftype schedtune_uclamp_files[] = {
	{
		.name = "sched_boost_no_override",
		.read_u64 = stune_no_override_read,
		.write_u64 = stune_no_override_write,
	},
	{
		.name = "colocate",
		.read_u64 = stune_colocate_read,
		.write_u64 = stune_colocate_write,
	},
	{
		.name = "boost",
		.read_s64 = stune_boost_read,
		.write_s64 = stune_boost_write,
	},
	{
		.name = "prefer_idle",
		.read_u64 = stune_prefer_idle_read,
		.write_u64 = stune_prefer_idle_write,
	},
	{ }	/* terminate */
};

struct cgroup_subsys schedtune_cgrp_subsys = {
	.css_alloc	= schedtune_uclamp_css_alloc,
	.css_online	= schedtune_uclamp_css_online,
	.css_free	= schedtune_uclamp_css_free,
	.attach		= schedtune_uclamp_attach,
	.legacy_cftypes	= schedtune_uclamp_files,
	.early_init	= 1,
};

static int __init schedtune_uclamp_init(void)
{
	schedtune_uclamp_initialized = true;
	pr_info("schedtune_uclamp: bridge initialized\n");
	return 0;
}
postcore_initcall(schedtune_uclamp_init);
