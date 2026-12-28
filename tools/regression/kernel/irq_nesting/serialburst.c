/*
 * Exercise nested IRQ dispatch on the serial console of a pc64 QEMU guest.
 * An affected kernel can panic.  Run only in a disposable guest.
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/cons.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/thread.h>
#include <sys/thread2.h>

static int
serialburst_modevent(module_t mod, int type, void *data)
{
	static const unsigned char block[128] = { 0x70, 0x03 };
	int cpu, i;

	if (type != MOD_LOAD)
		return 0;
	if (vmm_guest == VMM_GUEST_NONE || ncpus != 8 ||
	    cn_tab == NULL || cn_tab->cn_pri != CN_REMOTE)
		return ENXIO;

	/* Match the CPU placement of the original eight-vCPU reproducer. */
	cpu = mycpuid;
	lwkt_migratecpu(6);
	kprintf("SERIALBURST begin cpu=%d\n", mycpuid);
	for (i = 0; i < 96; ++i)
		hexdump(block, sizeof(block), "  TEST  ",
		    HD_OMIT_COUNT | HD_OMIT_CHARS | 16);
	kprintf("SERIALBURST done cpu=%d\n", mycpuid);
	lwkt_migratecpu(cpu);
	return 0;
}

static moduledata_t serialburst_mod = {
	"serialburst", serialburst_modevent, NULL
};
DECLARE_MODULE(serialburst, serialburst_mod, SI_SUB_DRIVERS, SI_ORDER_MIDDLE);
