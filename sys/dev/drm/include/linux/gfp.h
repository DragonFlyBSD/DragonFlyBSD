/*
 * Copyright (c) 2015-2020 François Tigeot <ftigeot@wolfpond.org>
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice unmodified, this list of conditions, and the following
 *    disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef _LINUX_GFP_H_
#define _LINUX_GFP_H_

#include <linux/mmdebug.h>
#include <linux/mmzone.h>
#include <linux/stddef.h>

#include <sys/malloc.h>
#include <vm/vm_page.h>
#include <vm/vm_page2.h>
#include <machine/bus_dma.h>

#define GFP_NOWAIT	(M_NOWAIT | M_CACHEALIGN)
#define GFP_ATOMIC	(M_NOWAIT | M_CACHEALIGN)
#define GFP_KERNEL	(M_WAITOK | M_CACHEALIGN)
#define GFP_TEMPORARY	GFP_KERNEL
#define GFP_USER	GFP_KERNEL
#define GFP_HIGHUSER	GFP_KERNEL

#define __GFP_ZERO		M_ZERO
#define __GFP_NORETRY		M_NULLOK
#define __GFP_RETRY_MAYFAIL	M_NULLOK

#define __GFP_HIGHMEM		0u	/* No particular meaning on DragonFly */
#define __GFP_IO		0u	/* No particular meaning on DragonFly */
#define __GFP_RECLAIM		0u
#define __GFP_RECLAIMABLE	0u
#define __GFP_NOWARN		0u
#define __GFP_NOFAIL		0u

#define __GFP_DMA32	0x10000u	/* XXX: MUST NOT collide with the M_XXX definitions */
#define GFP_DMA32	__GFP_DMA32

static inline void __free_page(struct page *page)
{
	vm_page_t m = (vm_page_t)page;

	if (m == NULL)
		return;

	/*
	 * TTM maps its pages without entering them into a VM object.  Once
	 * such a page has een mapped in two places (e.g., fork, a second
	 * mmap) the pmap sets PG_MAPPEDMULTI and cannot clear PG_MAPPED when
	 * the PTEs go, and vm_page_free() asserts that PG_MAPPED is clear.
	 * As the VM does before freeing a page, clear the stale mapping state
	 * first.
	 *
	 * vm_page_free_contig() frees ordinary pages like vm_page_freezwq()
	 * and returns pages from the low DMA reserve to that reserve.
	 */
	if (m->flags & (PG_MAPPED | PG_WRITEABLE)) {
		vm_page_busy_wait(m, FALSE, "pgzwq");
		vm_page_protect(m, VM_PROT_NONE);
		vm_page_wakeup(m);
	}
	vm_page_free_contig(m, PAGE_SIZE);
}

static inline struct page * alloc_page(int flags)
{
	int vmflags;

	if (flags & GFP_DMA32) {
		struct page *page;
		vm_page_t m;

		/*
		 * Only the low DMA reserve is below the 4GB limit.  Such a
		 * page is PG_FICTITIOUS and permanently wired, so
		 * __free_page() has to return it with vm_page_free_contig().
		 */
		page = (struct page *)vm_page_alloc_contig(0LLU,
		    BUS_SPACE_MAXADDR_32BIT, PAGE_SIZE, PAGE_SIZE,
		    PAGE_SIZE, VM_MEMATTR_DEFAULT);
		if (page != NULL && (flags & __GFP_ZERO)) {
			m = (vm_page_t)page;
			pmap_zero_page(VM_PAGE_TO_PHYS(m));
			m->valid = VM_PAGE_BITS_ALL;
		}
		return page;
	}

	vmflags = VM_ALLOC_NORMAL | VM_ALLOC_SYSTEM | VM_ALLOC_INTERRUPT;
	if (flags & __GFP_ZERO)
		vmflags |= VM_ALLOC_ZERO;
	return (struct page *)vm_page_alloczwq(0, vmflags);
}

static inline bool
gfpflags_allow_blocking(const gfp_t flags)
{
	return (flags & M_WAITOK);
}

/*
 * Allocate multiple contiguous pages. The DragonFly code can only do
 * multiple allocations via the free page reserve.  Linux does not appear
 * to restrict the address space, so neither do we.
 */
static inline struct page *
alloc_pages(gfp_t gfp_mask, unsigned int order)
{
	size_t bytes = PAGE_SIZE << order;
	struct vm_page *pgs;
	unsigned long i;

	pgs = vm_page_alloc_contig(0LLU, ~0LLU, bytes, bytes, bytes,
				   VM_MEMATTR_DEFAULT);
	if (pgs != NULL && (gfp_mask & __GFP_ZERO)) {
		for (i = 0; i < (1UL << order); i++)
			pmap_zero_page(VM_PAGE_TO_PHYS(&pgs[i]));
	}

	return (struct page*)pgs;
}

/*
 * Free multiple contiguous pages
 */
static inline void
__free_pages(struct page *pgs, unsigned int order)
{
	size_t bytes = PAGE_SIZE << order;

	vm_page_free_contig((struct vm_page *)pgs, bytes);
}

#endif	/* _LINUX_GFP_H_ */
