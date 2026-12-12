/*
 * Copyright (c) 2026 The DragonFly Project.  All rights reserved.
 *
 * Revocable views of provider-managed pages.
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/lock.h>
#include <sys/malloc.h>
#include <machine/limits.h>

#include <vm/vm.h>
#include <vm/vm_object.h>
#include <vm/vm_page.h>
#include <vm/vm_page2.h>
#include <vm/vm_pager.h>

/*
 * Fault admission for OBJT_VIEW objects.
 *
 * A view need not index pages in the object: its pager can return a page
 * owned elsewhere and vm_fault() enters it into the pmap directly.  A fault
 * is admitted from before the pager call until its final pmap_enter(), so
 * draining admitted faults and then removing PTEs through the object's
 * backing list leaves no mapping that predates the drain.
 *
 * An invalidation blocks new faults temporarily; they wait without locks
 * and retry.  A revocation closes admission permanently; faults fail.
 */
#define VIEW_CLOSED		0x80000000U	/* permanently revoked */
#define VIEW_INVALIDATIONS	0x7fffffffU	/* outstanding invalidations */

/*
 * Never wait here: a backing fault may already hold PIP and a busy page.
 * Check again under the shared lock in case a writer closed the view
 * between the initial check and lock acquisition.
 */
int
vm_view_is_closed(vm_object_t object)
{
	volatile u_int *statep = &object->un_pager.devp.access_state;

	KKASSERT(object->type == OBJT_VIEW || object->type == OBJT_DEAD);
	return ((*statep & VIEW_CLOSED) != 0);
}

int
vm_view_access_enter(vm_object_t object)
{
	struct lock *lk = &object->un_pager.devp.access_lock;
	volatile u_int *statep = &object->un_pager.devp.access_state;

	if (*statep == 0 && lockmgr(lk, LK_SHARED | LK_NOWAIT) == 0) {
		if (*statep == 0)
			return (0);
		lockmgr(lk, LK_RELEASE);
	}
	return ((*statep & VIEW_CLOSED) ? ENXIO : EAGAIN);
}

void
vm_view_access_exit(vm_object_t object)
{
	lockmgr(&object->un_pager.devp.access_lock, LK_RELEASE);
}

/*
 * Called without locks by a fault that got EAGAIN.  Returns once the
 * invalidations have finished or the object has been revoked.
 */
void
vm_view_access_wait(vm_object_t object)
{
	u_int *statep = &object->un_pager.devp.access_state;
	u_int state;

	for (;;) {
		tsleep_interlock(statep, 0);
		state = *statep;
		cpu_ccfence();
		if (state == 0 || (state & VIEW_CLOSED)) {
			crit_enter();
			tsleep_remove(curthread);
			crit_exit();
			break;
		}
		tsleep(statep, PINTERLOCKED, "viewinv", 0);
	}
}

/*
 * Remove the user mappings of [start, end) of an OBJT_VIEW object so
 * that the next access faults to the pager again.  The provider updates the
 * state its fault handler consults first, then invalidates.  Faults already
 * past admission are drained and their PTEs removed; new faults wait.
 * An end of 0 extends the interval from start to the end of the object.
 *
 * The caller holds a reference.  Even a partial invalidation drains all
 * admitted faults.  Do not call from the fault handler or hold locks or
 * busy pages that a fault may need.
 */
void
vm_view_invalidate(vm_object_t object, vm_pindex_t start, vm_pindex_t end)
{
	u_int *statep = &object->un_pager.devp.access_state;
	u_int state;

	KKASSERT(object->type == OBJT_VIEW || object->type == OBJT_DEAD);
	/* Keep faults out until the last overlapping invalidation finishes. */
	state = atomic_fetchadd_int(statep, 1);
	KKASSERT((state & VIEW_INVALIDATIONS) != VIEW_INVALIDATIONS);
	lockmgr(&object->un_pager.devp.access_lock, LK_EXCLUSIVE);
	if (object->type != OBJT_DEAD)
		vm_object_page_remove(object, start, end, FALSE);
	lockmgr(&object->un_pager.devp.access_lock, LK_RELEASE);
	state = atomic_fetchadd_int(statep, -1);
	if ((state & VIEW_INVALIDATIONS) == 1)
		wakeup(statep);
}

/*
 * Permanently revoke all user access to an OBJT_VIEW object.  New
 * faults fail, admitted faults are drained, every PTE is removed through
 * the backing list, and the pager destructor runs now, while the provider
 * is still present.  Faults reaching the dead view no longer call the
 * provider.  Pages already copied into a private shadow remain usable.
 *
 * The caller holds a reference, has stopped publishing mappings and
 * reusing the pager handle, and has quiesced independent kernel users.
 * The same fault handler and busy page rules as for invalidation apply.
 * A later or concurrent call waits for the first to finish.
 */
void
vm_view_revoke(vm_object_t object)
{
	u_int *statep = &object->un_pager.devp.access_state;

	/* Close before waiting for readers, including an in-flight pager. */
	atomic_set_int(statep, VIEW_CLOSED);
	wakeup(statep);
	lockmgr(&object->un_pager.devp.access_lock, LK_EXCLUSIVE);
	if (object->type != OBJT_DEAD) {
		KKASSERT(object->type == OBJT_VIEW);
		vm_object_hold(object);
		vm_object_page_remove(object, 0, 0, FALSE);
		vm_object_pip_wait(object, "viewrev");
		vm_pager_deallocate(object);
		object->handle = NULL;
		object->type = OBJT_DEAD;
		vm_object_drop(object);
	}
	lockmgr(&object->un_pager.devp.access_lock, LK_RELEASE);
}
