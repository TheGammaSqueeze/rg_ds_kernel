// SPDX-License-Identifier: GPL-2.0
/*
 * GammaOS: the attach point for azahar-nano's native execution module (include/linux/gammaos_nce.h).
 * One module at a time; the static branch in the exception paths is on only while one is attached.
 */
#include <linux/errno.h>
#include <linux/export.h>
#include <linux/gammaos_nce.h>
#include <linux/moduleparam.h>
#include <linux/mutex.h>
#include <linux/rcupdate.h>

/* (the interface's version for user space, which picks the module to load by it) */
static int abi = GAMMAOS_NCE_ABI;
module_param(abi, int, 0444);

DEFINE_STATIC_KEY_FALSE(gammaos_nce_on);
EXPORT_SYMBOL_GPL(gammaos_nce_on);

const struct gammaos_nce_hooks __rcu *gammaos_nce_hooks;
EXPORT_SYMBOL_GPL(gammaos_nce_hooks);

static DEFINE_MUTEX(gammaos_nce_lock);

int gammaos_nce_attach(const struct gammaos_nce_hooks *hooks)
{
	int ret = 0;

	if (!hooks || !hooks->svc || !hooks->fault || !hooks->resume)
		return -EINVAL;
	mutex_lock(&gammaos_nce_lock);
	if (rcu_access_pointer(gammaos_nce_hooks)) {
		ret = -EBUSY;
	} else {
		/* the hooks are in place before any exception path can see the branch on */
		rcu_assign_pointer(gammaos_nce_hooks, hooks);
		static_branch_enable(&gammaos_nce_on);
	}
	mutex_unlock(&gammaos_nce_lock);
	return ret;
}
EXPORT_SYMBOL_GPL(gammaos_nce_attach);

void gammaos_nce_detach(const struct gammaos_nce_hooks *hooks)
{
	mutex_lock(&gammaos_nce_lock);
	if (rcu_access_pointer(gammaos_nce_hooks) == hooks) {
		static_branch_disable(&gammaos_nce_on);
		RCU_INIT_POINTER(gammaos_nce_hooks, NULL);
		/* calls already inside a hook finish before the module's code can go */
		synchronize_rcu();
	}
	mutex_unlock(&gammaos_nce_lock);
}
EXPORT_SYMBOL_GPL(gammaos_nce_detach);
