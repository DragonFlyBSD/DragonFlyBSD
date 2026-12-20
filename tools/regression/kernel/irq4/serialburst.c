/*
 * QEMU-only reproducer for nested IRQ 4 dispatch on DragonFly/pc64.
 * Run in an 8-vCPU guest with sio0 as console and -serial file:serial.log.
 * This can panic the guest. Do not load on the host.
 */
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/kernel.h>
#include <sys/module.h>
#include <sys/thread.h>
#include <sys/thread2.h>

static volatile int finished;

static void
burst(void *arg)
{
	static const unsigned char block[128] = { 0x70, 0x03 };

	kprintf("SERIALBURST begin cpu=%d\n", mycpuid);
	for (int i = 0; i < 96; ++i)
		hexdump(block, sizeof(block), "  TEST  ",
		    HD_OMIT_COUNT | HD_OMIT_CHARS | 16);
	kprintf("SERIALBURST done cpu=%d\n", mycpuid);
	finished = 1;
}

static int
event(module_t mod, int type, void *data)
{
	struct thread *td;
	int error;

	if (type != MOD_LOAD)
		return 0;
	if (ncpus != 8)
		return EINVAL;
	error = lwkt_create(burst, NULL, &td, NULL, 0, 6, "serialburst");
	if (error)
		return error;
	while (!finished)
		tsleep(&finished, 0, "burst", 1);
	return 0;
}

static moduledata_t mod = { "serialburst", event, NULL };
DECLARE_MODULE(serialburst, mod, SI_SUB_DRIVERS, SI_ORDER_MIDDLE);
