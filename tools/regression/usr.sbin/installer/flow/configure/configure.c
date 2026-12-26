/*
 * configure: the network settings of the Configure an Installed System
 * menu, straight after an install, and of the Live CD Environment menu,
 * and the resolv.conf they leave.
 *
 * resolvconf(8) doesn't replace a resolv.conf it didn't write, so the
 * installer must not leave one without a nameserver: those from DHCP
 * would never get in.
 *
 * not_configured   install, no configuration: no resolv.conf
 * dhcp             an interface with DHCP: no resolv.conf
 * dhcp_domain      the same, and a hostname and domain: no resolv.conf,
 *                  the domain is in rc.conf's hostname
 * static           an interface set by hand, with a nameserver and a
 *                  domain: a resolv.conf with both
 * domain_later     Live CD Environment: an interface set by hand as in
 *                  static, and another domain in a second visit: it is
 *                  added to the resolv.conf the first one made
 *
 * The interface is lo0, which every system has; nothing is done to it,
 * as ifconfig and dhclient are stubs.
 */

#include <limits.h>
#include <stdio.h>

#include "cases.h"

#define INSTALL								\
	{ "welcome", "install", NULL },					\
	{ "begin_install", "proceed", NULL },				\
	{ "dialog", "UEFI", NULL },					\
	{ "select_disk", "da0", NULL },					\
	{ "confirm_dangerous_action", "ok", NULL },			\
	{ "inform", "ok", NULL },					\
	{ "dialog", "Use_HAMMER2", NULL },				\
	{ "create_subpartitions", "ok", NULL },				\
	{ "confirm_dangerous_action", "ok", NULL },			\
	{ "install_os", "ok", NULL }

#define DHCP								\
	{ "configure_menu", "assign_ip", NULL },			\
	{ "assign_ip", "lo0", NULL },					\
	{ "dialog", "Use_DHCP", NULL },					\
	{ "inform", "ok", NULL }		/* ifconfig's output */

#define DOMAIN								\
	{ "configure_menu", "assign_hostname_domain", NULL },		\
	{ "set_hostname_domain", "ok",					\
	    "hostname=testhost;domain=example.org" }

#define DONE								\
	{ "configure_menu", "cancel", NULL },				\
	{ "welcome", "exit", NULL }

static const struct tfe_step not_configured[] = {
	INSTALL,
	{ "dialog", "Return_to_Welcome_Menu", NULL },
	{ "welcome", "exit", NULL },
};

static const struct tfe_step dhcp[] = {
	INSTALL,
	{ "dialog", "Configure_this_System", NULL },
	DHCP,
	DONE,
};

static const struct tfe_step dhcp_domain[] = {
	INSTALL,
	{ "dialog", "Configure_this_System", NULL },
	DHCP,
	DOMAIN,
	DONE,
};

static const struct tfe_step static_ip[] = {
	INSTALL,
	{ "dialog", "Configure_this_System", NULL },
	{ "configure_menu", "assign_ip", NULL },
	{ "assign_ip", "lo0", NULL },
	{ "dialog", "Configure_Manually", NULL },
	{ "assign_ip", "ok", "interface_ip=192.0.2.10;"
	    "interface_netmask=255.255.255.0;defaultrouter=192.0.2.1;"
	    "dns_resolver=192.0.2.53;hostname=testhost;domain=example.org" },
	{ "inform", "ok", NULL },
	DONE,
};

static const struct tfe_step domain_later[] = {
	{ "welcome", "utilities", NULL },
	{ "utilities_menu", "environment", NULL },
	{ "environment_menu", "assign_ip", NULL },
	{ "assign_ip", "lo0", NULL },
	{ "dialog", "Configure_Manually", NULL },
	{ "assign_ip", "ok", "interface_ip=192.0.2.10;"
	    "interface_netmask=255.255.255.0;defaultrouter=192.0.2.1;"
	    "dns_resolver=192.0.2.53;hostname=testhost;domain=example.net" },
	{ "inform", "ok", NULL },
	{ "environment_menu", "cancel", NULL },
	{ "utilities_menu", "environment", NULL },
	{ "environment_menu", "assign_hostname_domain", NULL },
	{ "set_hostname_domain", "ok",
	    "hostname=testhost;domain=example.org" },
	{ "environment_menu", "cancel", NULL },
	{ "utilities_menu", "cancel", NULL },
	{ "welcome", "exit", NULL },
};

/* The target has no resolv.conf; if it has, show it. */
static int
no_resolv_conf(const struct inst *in)
{
	char path[PATH_MAX], line[256];
	FILE *f;

	snprintf(path, sizeof(path), "%smnt/etc/resolv.conf", in->root);
	if ((f = fopen(path, "r")) == NULL)
		return (0);
	fprintf(stderr, "the target has a resolv.conf:\n");
	while (fgets(line, sizeof(line), f) != NULL)
		fprintf(stderr, "| %s", line);
	fclose(f);
	return (1);
}

static const struct test_case cases[] = {
	{ "not_configured", STEPS(not_configured), .check = no_resolv_conf },
	{ "dhcp", STEPS(dhcp), .check = no_resolv_conf },
	{ "dhcp_domain", STEPS(dhcp_domain), .files = { "mnt/etc/rc.conf" },
	    .check = no_resolv_conf },
	{ "static", STEPS(static_ip), .files = { "mnt/etc/resolv.conf" } },
	{ "domain_later", STEPS(domain_later),
	    .files = { "etc/resolv.conf" } },
};

int
main(int argc, char **argv)
{
	return (run_cases(argc, argv, cases, NELEM(cases)));
}
