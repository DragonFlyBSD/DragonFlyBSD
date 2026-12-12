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

static MALLOC_DEFINE(M_VM_VIEW, "vm_view", "wired memory views");

struct vm_view {
	vm_object_t backing;
	vm_pindex_t first;
};

static int
vm_view_ctor(void *handle __unused, vm_ooffset_t size __unused,
    vm_prot_t prot __unused, vm_ooffset_t offset __unused,
    struct ucred *cred __unused, u_short *color)
{
	*color = 0;
	return (0);
}

static void
vm_view_dtor(void *handle)
{
	struct vm_view *view = handle;

	vm_object_deallocate(view->backing);
	kfree(view, M_VM_VIEW);
}

/*
 * A RAM view borrows a resident, wired page without inserting it into the
 * view.  The provider owns the residency contract; the core never allocates
 * or pages in the backing object.
 */
static int
vm_view_fault(vm_object_t object, vm_ooffset_t offset, int prot __unused,
    vm_page_t *mres)
{
	struct vm_view *view = object->handle;
	vm_object_t backing = view->backing;
	vm_pindex_t index = OFF_TO_IDX(offset);
	vm_page_t m;

	if (index >= object->size)
		return (VM_PAGER_BAD);
	vm_object_hold(backing);
	m = vm_page_lookup_busy_wait(backing, view->first + index, TRUE,
	    "vmview");
	if (m == NULL || m->valid != VM_PAGE_BITS_ALL || m->wire_count == 0) {
		if (m != NULL)
			vm_page_wakeup(m);
		vm_object_drop(backing);
		return (VM_PAGER_ERROR);
	}
	/* The pager cannot observe write access; dirty conservatively. */
	vm_page_dirty(m);
	vm_object_drop(backing);
	*mres = m;
	return (VM_PAGER_OK);
}

static struct cdev_pager_ops vm_view_ops = {
	.cdev_pg_ctor = vm_view_ctor,
	.cdev_pg_dtor = vm_view_dtor,
	.cdev_pg_fault = vm_view_fault
};

/*
 * Export [first, first + count) at offset zero in a new object.
 * The caller owns the wires until all views have been revoked or freed.
 * Each view holds a backing reference and has its own pager lookup key.
 */
vm_object_t
vm_view_create(vm_object_t backing, vm_pindex_t first, vm_pindex_t count)
{
	struct vm_view *view;
	vm_object_t object;

	KKASSERT(backing != NULL);
	if (count == 0 || count > OFF_TO_IDX(OFF_MAX))
		return (NULL);
	vm_object_hold_shared(backing);
	if ((backing->flags & OBJ_DEAD) ||
	    (backing->type != OBJT_DEFAULT && backing->type != OBJT_SWAP) ||
	    first >= backing->size || count > backing->size - first) {
		vm_object_drop(backing);
		return (NULL);
	}
	vm_object_reference_locked(backing);
	vm_object_drop(backing);

	view = kmalloc(sizeof(*view), M_VM_VIEW, M_WAITOK);
	view->backing = backing;
	view->first = first;
	object = cdev_pager_allocate(view, OBJT_VIEW, &vm_view_ops,
	    IDX_TO_OFF(count), VM_PROT_DEFAULT, 0, NULL);
	if (object == NULL)
		vm_view_dtor(view);
	return (object);
}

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
