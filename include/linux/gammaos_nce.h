/* SPDX-License-Identifier: GPL-2.0 */
/*
 * GammaOS: direct calls from the arm64 exception paths into azahar-nano's native execution
 * module (gammaos_nce32), which runs a 3DS guest's 32-bit code on the emulator's own thread.
 *
 * The module needs three moments of that thread: a 32-bit system call, a fault that would become
 * a signal, and the way back to user mode with work pending. Without these calls it can only see
 * them through tracepoints, which every system call and context switch of every thread on the
 * console then pays for. With them, each moment is one static branch that stays off until the
 * module attaches, and one call while it is attached.
 *
 * A call runs under rcu_read_lock(): gammaos_nce_detach() waits for the calls in flight, so the
 * module can be unloaded and loaded again while the emulator runs.
 */
#ifndef _LINUX_GAMMAOS_NCE_H
#define _LINUX_GAMMAOS_NCE_H

#include <linux/compiler.h>
#include <linux/jump_label.h>
#include <linux/rcupdate.h>
#include <linux/types.h>

struct pt_regs;

struct gammaos_nce_hooks {
	/* a 32-bit system call from user mode: true when the module took it (the call is not made) */
	bool (*svc)(struct pt_regs *regs);
	/* a fault about to be sent as a signal to the current thread: true when the module took it
	 * (no signal is sent) */
	bool (*fault)(int sig, int code, unsigned long addr);
	/* the current thread is about to return to user mode with work pending */
	void (*resume)(struct pt_regs *regs);
	/* optional: a 64-bit system call GAMMAOS_NCE_RUN_NR, made with interrupts on and the call
	 * marked as none (no restart): true when the module took it, its result in x0 */
	bool (*run)(struct pt_regs *regs);
};

/* The system call number the module's runner enters the guest with: no file lookup, permission or
 * notification work of a write() or ioctl() to the device on every entry. Outside the kernel's
 * range, so a kernel or module without it answers -ENOSYS. */
#define GAMMAOS_NCE_RUN_NR 0x4e43

/* The version of this interface, readable at /sys/module/gammaos_nce/parameters/abi: a module is
 * built for one version and does not load on a kernel with another (its symbol versions differ).
 * 1: svc, fault, resume. 2: and run. */
#define GAMMAOS_NCE_ABI 2

#ifdef CONFIG_GAMMAOS_NCE_HOOKS

DECLARE_STATIC_KEY_FALSE(gammaos_nce_on);
extern const struct gammaos_nce_hooks __rcu *gammaos_nce_hooks;

int gammaos_nce_attach(const struct gammaos_nce_hooks *hooks);
void gammaos_nce_detach(const struct gammaos_nce_hooks *hooks);

static __always_inline bool gammaos_nce_svc(struct pt_regs *regs)
{
	const struct gammaos_nce_hooks *h;
	bool taken = false;

	if (!static_branch_unlikely(&gammaos_nce_on))
		return false;
	rcu_read_lock();
	h = rcu_dereference(gammaos_nce_hooks);
	if (h)
		taken = h->svc(regs);
	rcu_read_unlock();
	return taken;
}

static __always_inline bool gammaos_nce_fault(int sig, int code, unsigned long addr)
{
	const struct gammaos_nce_hooks *h;
	bool taken = false;

	if (!static_branch_unlikely(&gammaos_nce_on))
		return false;
	rcu_read_lock();
	h = rcu_dereference(gammaos_nce_hooks);
	if (h)
		taken = h->fault(sig, code, addr);
	rcu_read_unlock();
	return taken;
}

static __always_inline void gammaos_nce_resume(struct pt_regs *regs)
{
	const struct gammaos_nce_hooks *h;

	if (!static_branch_unlikely(&gammaos_nce_on))
		return;
	rcu_read_lock();
	h = rcu_dereference(gammaos_nce_hooks);
	if (h)
		h->resume(regs);
	rcu_read_unlock();
}

static __always_inline bool gammaos_nce_run(struct pt_regs *regs)
{
	const struct gammaos_nce_hooks *h;
	bool taken = false;

	rcu_read_lock();
	h = rcu_dereference(gammaos_nce_hooks);
	if (h && h->run)
		taken = h->run(regs);
	rcu_read_unlock();
	return taken;
}

#else

static inline bool gammaos_nce_svc(struct pt_regs *regs) { return false; }
static inline bool gammaos_nce_fault(int sig, int code, unsigned long addr) { return false; }
static inline void gammaos_nce_resume(struct pt_regs *regs) { }
static inline bool gammaos_nce_run(struct pt_regs *regs) { return false; }

#endif /* CONFIG_GAMMAOS_NCE_HOOKS */

#endif /* _LINUX_GAMMAOS_NCE_H */
