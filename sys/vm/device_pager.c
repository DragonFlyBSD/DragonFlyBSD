/*
 * (MPSAFE)
 *
 * Copyright (c) 1990 University of Utah.
 * Copyright (c) 1991, 1993
 *	The Regents of the University of California.  All rights reserved.
 *
 * This code is derived from software contributed to Berkeley by
 * the Systems Programming Group of the University of Utah Computer
 * Science Department.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 * 3. Neither the name of the University nor the names of its contributors
 *    may be used to endorse or promote products derived from this software
 *    without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE REGENTS AND CONTRIBUTORS ``AS IS'' AND
 * ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE
 * ARE DISCLAIMED.  IN NO EVENT SHALL THE REGENTS OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS
 * OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION)
 * HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
 * LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY
 * OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF
 * SUCH DAMAGE.
 *
 *	@(#)device_pager.c	8.1 (Berkeley) 6/11/93
 * $FreeBSD: src/sys/vm/device_pager.c,v 1.46.2.1 2000/08/02 21:54:37 peter Exp $
 */

#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/conf.h>
#include <sys/mman.h>
#include <sys/device.h>
#include <sys/queue.h>
#include <sys/malloc.h>
#include <sys/mutex2.h>

#include <vm/vm.h>
#include <vm/vm_object.h>
#include <vm/vm_page.h>
#include <vm/vm_pager.h>
#include <vm/vm_zone.h>
#include <vm/vm_page2.h>

static	pgo_dealloc_t		dev_pager_dealloc;
static	pgo_getpage_t		dev_pager_getpage;
static	pgo_putpages_t		dev_pager_putpages;
static	pgo_haspage_t		dev_pager_haspage;

struct pagerops devicepagerops = {
	.pgo_dealloc =		dev_pager_dealloc,
	.pgo_getpage =		dev_pager_getpage,
	.pgo_putpages =		dev_pager_putpages,
	.pgo_haspage =		dev_pager_haspage
};

/* list of device pager objects */
static TAILQ_HEAD(, vm_page) dev_freepages_list =
		TAILQ_HEAD_INITIALIZER(dev_freepages_list);
static MALLOC_DEFINE(M_FICTITIOUS_PAGES, "device-mapped pages",
		"Device mapped pages");

static vm_page_t dev_pager_getfake (vm_paddr_t, int);
static void dev_pager_putfake (vm_page_t);

/* list of device pager objects */
static struct pagerlst dev_pager_object_list =
		TAILQ_HEAD_INITIALIZER(dev_pager_object_list);
/* protect list manipulation */
static struct mtx dev_pager_mtx = MTX_INITIALIZER("devpgr");

static int old_dev_pager_ctor(void *handle, vm_ooffset_t size, vm_prot_t prot,
    vm_ooffset_t foff, struct ucred *cred, u_short *pg_color);
static void old_dev_pager_dtor(void *handle);
static int old_dev_pager_fault(vm_object_t object, vm_ooffset_t offset,
    int prot, vm_page_t *mres);

static struct cdev_pager_ops old_dev_pager_ops = {
	.cdev_pg_ctor = old_dev_pager_ctor,
	.cdev_pg_dtor = old_dev_pager_dtor,
	.cdev_pg_fault = old_dev_pager_fault
};

static vm_object_t
cdev_pager_lookup_locked(void *handle, vm_pindex_t pindex)
{
	vm_object_t object;

again:
	object = vm_pager_object_lookup(&dev_pager_object_list, handle);
	if (object != NULL) {
		if (object->un_pager.devp.ops == NULL) {
			/* This object is reserved during the allocation. */
			mtxsleep(&object->un_pager.devp.ops, &dev_pager_mtx, 0,
				 "cdplkp", 0);
			mtx_unlock(&dev_pager_mtx);
			vm_object_deallocate(object);
			mtx_lock(&dev_pager_mtx);
			goto again;
		}

		if (pindex > 0) {
			/*
			 * Called from cdev_pager_allocate() and raced with
			 * other thread with allocating object.
			 */
			vm_object_hold(object);
			if (pindex > object->size)
				object->size = pindex;
			vm_object_drop(object);
		}
	}

	return (object);
}

vm_object_t
cdev_pager_lookup(void *handle)
{
	vm_object_t object;

	mtx_lock(&dev_pager_mtx);
	object = cdev_pager_lookup_locked(handle, 0);
	mtx_unlock(&dev_pager_mtx);

	return (object);
}

vm_object_t
cdev_pager_allocate(void *handle, enum obj_type tp, struct cdev_pager_ops *ops,
	vm_ooffset_t size, vm_prot_t prot, vm_ooffset_t foff, struct ucred *cred)
{
	cdev_t dev;
	vm_object_t object, object1;
	vm_pindex_t pindex;
	u_short color;
	int error;

	/*
	 * Offset should be page aligned.
	 */
	if (foff & PAGE_MASK)
		return (NULL);

	size = round_page64(size);
	pindex = OFF_TO_IDX(foff + size);

	/*
	 * Look up pager and handle races.
	 */
	mtx_lock(&dev_pager_mtx);
	object = cdev_pager_lookup_locked(handle, pindex);
	mtx_unlock(&dev_pager_mtx);
	if (object != NULL) {
		KASSERT(object->type == tp,
			("Inconsistent device pager type %p %d", object, tp));
		KKASSERT(object->un_pager.devp.ops == ops);
		return (object);
	}

	/* Reserve an object before calling the constructor. */
	object1 = vm_object_allocate_hold(tp, pindex);

	mtx_lock(&dev_pager_mtx);
	object = cdev_pager_lookup_locked(handle, pindex);
	if (object != NULL) {
		mtx_unlock(&dev_pager_mtx);
		object1->type = OBJT_DEAD;
		vm_object_drop(object1);
		vm_object_deallocate(object1);
		KASSERT(object->type == tp,
			("Inconsistent device pager type %p %d", object, tp));
		KKASSERT(object->un_pager.devp.ops == ops);
		return (object);
	}

	object = object1;
	object->handle = handle;
	object->un_pager.devp.dev = handle;
	object->un_pager.devp.ops = NULL; /* sentinel to detect race */
	TAILQ_INIT(&object->un_pager.devp.devp_pglist);
	if (tp == OBJT_VIEW) {
		lockinit(&object->un_pager.devp.access_lock, "view", 0, 0);
		object->un_pager.devp.access_state = 0;
	}
	TAILQ_INSERT_TAIL(&dev_pager_object_list, object, pager_object_entry);
	vm_object_drop(object);

	/* Only call the constructor once per object. */
	mtx_unlock(&dev_pager_mtx);
	error = ops->cdev_pg_ctor(handle, size, prot, foff, cred, &color);
	mtx_lock(&dev_pager_mtx);
	if (error != 0) {
		TAILQ_REMOVE(&dev_pager_object_list, object,
			     pager_object_entry);
		vm_object_hold(object);
		object->type = OBJT_DEAD;
		vm_object_drop(object);
		wakeup(&object->un_pager.devp.ops);
		mtx_unlock(&dev_pager_mtx);
		vm_object_deallocate(object);
		return (NULL);
	}

	vm_object_hold(object);
	object->un_pager.devp.ops = ops;
	/* Handle is only a device for old_dev_pager_ctor. */
	if (ops->cdev_pg_ctor == old_dev_pager_ctor) {
		dev = handle;
		dev->si_object = object;
	}
	vm_object_drop(object);
	wakeup(&object->un_pager.devp.ops);
	mtx_unlock(&dev_pager_mtx);

	return (object);
}

/*
 * No requirements.
 */
vm_object_t
dev_pager_alloc(void *handle, off_t size, vm_prot_t prot, off_t foff)
{
	return (cdev_pager_allocate(handle, OBJT_DEVICE, &old_dev_pager_ops,
				    size, prot, foff, NULL));
}

/*
 * Caller must hold object lock.
 */
void
cdev_pager_free_page(vm_object_t object, vm_page_t m)
{
	if (object->type == OBJT_VIEW) {
		KKASSERT((m->flags & PG_FICTITIOUS) != 0);
		pmap_page_protect(m, VM_PROT_NONE);
		vm_page_remove(m);
		vm_page_wakeup(m);
	} else if (object->type == OBJT_DEVICE) {
		TAILQ_REMOVE(&object->un_pager.devp.devp_pglist, m, pageq);
		dev_pager_putfake(m);
	}
}

/*
 * No requirements.
 */
static void
dev_pager_dealloc(vm_object_t object)
{
	vm_page_t m;

	/*
	 * Retire the lookup key before the destructor can free it.
	 * The callback may reenter the pager, so run it unlocked.
	 */
	mtx_lock(&dev_pager_mtx);
	TAILQ_REMOVE(&dev_pager_object_list, object, pager_object_entry);
	mtx_unlock(&dev_pager_mtx);

	object->un_pager.devp.ops->cdev_pg_dtor(object->un_pager.devp.dev);

	if (object->type == OBJT_DEVICE) {
		/*
		 * Free up our fake pages.
		 */
		while ((m = TAILQ_FIRST(&object->un_pager.devp.devp_pglist)) !=
		       NULL) {
			TAILQ_REMOVE(&object->un_pager.devp.devp_pglist,
				     m, pageq);
			dev_pager_putfake(m);
		}
	}
}

/*
 * No requirements.
 *
 * WARNING! Do not obtain dev_pager_mtx here, doing so will cause a
 *	    deadlock in DRMs VM paging code.
 */
static int
dev_pager_getpage(vm_object_t object, vm_pindex_t pindex,
		  vm_page_t *mpp, int seqaccess)
{
	int error;

	error = object->un_pager.devp.ops->cdev_pg_fault(
			object, IDX_TO_OFF(pindex),
			PROT_READ, mpp);

	return (error);
}

/*
 * No requirements.
 */
static void
dev_pager_putpages(vm_object_t object, vm_page_t *m,
		   int count, int flags, int *rtvals)
{
	panic("dev_pager_putpage called");
}

/*
 * No requirements.
 */
static boolean_t
dev_pager_haspage(vm_object_t object, vm_pindex_t pindex)
{
	return (TRUE);
}

/*
 * The caller does not need to hold dev_pager_mtx() but caller must ensure
 * no page-use collision.
 */
static vm_page_t
dev_pager_getfake(vm_paddr_t paddr, int pat_mode)
{
	vm_page_t m;

	m = kmalloc(sizeof(*m), M_FICTITIOUS_PAGES, M_WAITOK|M_ZERO);

	pmap_page_init(m);

	m->flags = PG_FICTITIOUS | PG_UNQUEUED;
	m->valid = VM_PAGE_BITS_ALL;
	m->dirty = 0;
	m->queue = PQ_NONE;
	m->object = NULL;

	m->busy_count = PBUSY_LOCKED;
	m->wire_count = 1;
	m->hold_count = 0;
	m->phys_addr = paddr;
	m->pat_mode = pat_mode;

	spin_init(&m->spin, "dev_page");

	return (m);
}

/*
 * The caller does not need to hold dev_pager_mtx() but caller must ensure
 * no page-use collision within the object.
 */
static void
dev_pager_putfake(vm_page_t m)
{
	if (!(m->flags & PG_FICTITIOUS))
		panic("dev_pager_putfake: bad page");
	KKASSERT(m->object == NULL);
	KKASSERT(m->hold_count == 0);
	kfree(m, M_FICTITIOUS_PAGES);
}

static int
old_dev_pager_ctor(void *handle, vm_ooffset_t size, vm_prot_t prot,
    vm_ooffset_t foff, struct ucred *cred,  u_short *color)
{
	unsigned int npages;
	vm_offset_t off;
	cdev_t dev;

	dev = handle;

	/*
	 * Check that the specified range of the device allows the desired
	 * protection.
	 *
	 * XXX assumes VM_PROT_* == PROT_*
	 */
	npages = OFF_TO_IDX(size);
	for (off = foff; npages--; off += PAGE_SIZE) {
		if (dev_dmmap(dev, off, (int)prot, NULL) == -1)
			return (EINVAL);
	}

	return (0);
}

static void old_dev_pager_dtor(void *handle)
{
	cdev_t dev;

	dev = handle;
	if (dev != NULL) {
		KKASSERT(dev->si_object);
		dev->si_object = NULL;
	}
}

static int
old_dev_pager_fault(vm_object_t object, vm_ooffset_t offset,
		    int prot, vm_page_t *mres)
{
	vm_paddr_t paddr;
	vm_page_t page;
	vm_offset_t pidx = OFF_TO_IDX(offset);
	cdev_t dev;

	page = *mres;
	dev = object->handle;

	paddr = pmap_phys_address(dev_dmmap(dev, offset, prot, NULL));
	KASSERT(paddr != -1,("dev_pager_getpage: map function returns error"));
	KKASSERT(object->type == OBJT_DEVICE);

	if (page->flags & PG_FICTITIOUS) {
		/*
		 * If the passed in reqpage page is already a fake page,
		 * update it with the new physical address.
		 */
		page->phys_addr = paddr;
		page->valid = VM_PAGE_BITS_ALL;
	} else {
		/*
		 * Replace the passed in reqpage page with our own fake page
		 * and free up all the original pages.  Object lock must be
		 * held when manipulating devp_pglist and inserting the
		 * page.
		 */
		page = dev_pager_getfake(paddr, object->memattr);
		vm_object_hold(object);
		TAILQ_INSERT_TAIL(&object->un_pager.devp.devp_pglist,
				  page, pageq);
		vm_page_free(*mres);
		if (vm_page_insert(page, object, pidx) == FALSE) {
			panic("dev_pager_getpage: page (%p,%016jx) exists",
			      object, (uintmax_t)pidx);
		}
		vm_object_drop(object);
	}
	return (VM_PAGER_OK);
}
