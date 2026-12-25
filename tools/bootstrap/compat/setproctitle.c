/* Darwin lacks the process title updates used by GCC's LTO diagnostics. */
void
setproctitle(const char *name, ...)
{
	(void)name;
}
