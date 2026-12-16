#!/bin/sh
#
# Stand-in for an installer command in a flow test's root (mkroot.sh
# links every command in cmdnames.conf to a copy of this script).
#
# - Read-only tools (awk, cat, echo, grep, sed, sh, test, xargs, yes)
#   run the real program and are not recorded: they change nothing,
#   and as stages of a pipeline they would record in no fixed order.
# - Every other command records "name args" in $INSTALLER_TEST_LOG,
#   with the test root shown as ROOT/, and exits with the status given
#   for it in $INSTALLER_TEST_FAIL ("name=status ...") if any.
# - Tools that change files (chmod, cp, cpdup, ln, mkdir, mv, rm, touch)
#   then run the real program, but only on paths inside the test root.
# - Everything else (fdisk, gpt, newfs*, mount*, cryptsetup, dd, pw,
#   date, killall, ...) only records and succeeds.
# - A command that is not read-only first prints the file .output/<name>
#   in the test root, if a test put one there.

name=${0##*/}
root=${INSTALLER_TEST_ROOT%/}

case $name in
awk|cat|echo|grep|sed|sh|test|xargs|yes)
	for d in /bin /usr/bin; do
		if [ -x "$d/$name" ]; then
			exec "$d/$name" "$@"
		fi
	done
	exit 127
	;;
esac

{
	printf '%s' "$name"
	for arg; do
		printf ' %s' "$arg"
	done
	printf '\n'
} | sed "s|${root}/|ROOT/|g" >> "$INSTALLER_TEST_LOG"

# The label written with "disklabel64 -R ... protofile" goes into the
# log too, indented, so tests see the partition sizes.
if [ "$name" = disklabel64 ]; then
	case " $* " in
	*" -R "*)
		for proto; do :; done
		[ -f "$proto" ] && sed 's/^/	| /' "$proto" >> "$INSTALLER_TEST_LOG"
		;;
	esac
fi

# Output a test gave this command.
if [ -f "$root/.output/$name" ]; then
	cat "$root/.output/$name"
fi

for f in $INSTALLER_TEST_FAIL; do
	if [ "${f%%=*}" = "$name" ]; then
		exit "${f#*=}"
	fi
done

run_real()
{
	for d in /bin /usr/bin /sbin /usr/sbin; do
		if [ -x "$d/$name" ]; then
			exec "$d/$name" "$@"
		fi
	done
	echo "stub: no real $name" >&2
	exit 127
}

in_root()
{
	for arg; do
		case $arg in
		"$root"|"$root"/*)
			;;
		/tmp/env.before|/tmp/env.after)
			# Removed by the command table reader, which runs
			# before the backend knows its temporary directory
			# and uses /tmp/ (libinstaller/confed.c).
			;;
		/*)
			echo "stub: $name outside the test root: $arg" |
			    tee -a "$INSTALLER_TEST_LOG" >&2
			exit 1
			;;
		esac
	done
}

case $name in
chmod|cp|cpdup|ln|mkdir|mv|rm|touch)
	in_root "$@"
	run_real "$@"
	;;
*)
	exit 0
	;;
esac
