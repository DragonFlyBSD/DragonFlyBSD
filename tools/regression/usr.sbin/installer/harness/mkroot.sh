#!/bin/sh
#
# mkroot.sh ROOT SRCTOP
#
# Make a test root for the installer's flow tests: the backend runs with
# ROOT as its -o root, so every command path it builds (ROOT + the
# cmdnames.conf entry) lands here.  Each command is a stub (stub.sh);
# the source tree it copies (sources.conf) is an empty skeleton.

set -e

root=${1%/}
srctop=$2
here=$(cd "$(dirname "$0")" && pwd)
share=$srctop/share/installer

cd "$root"
mkdir -p tmp mnt usr/share/installer boot var/run
cp "$here/stub.sh" .stub
chmod 755 .stub

# The command table, with the temporary directory inside the root.
sed -e "s|^INSTALLER_TEMP=.*|INSTALLER_TEMP=\"$root/tmp/\"|" \
    "$share/cmdnames.conf" > usr/share/installer/cmdnames.conf
cp "$share/sources.conf" usr/share/installer/sources.conf

# Every command in the table becomes a stub.
sed -n -e 's/^[A-Z0-9_]*="*\([^ "]*\).*/\1/p' "$share/cmdnames.conf" |
while read -r path; do
	case $path in
	/*|var/*)		# INSTALLER_TEMP, DMESG_BOOT: not commands
		continue
		;;
	esac
	mkdir -p "$(dirname "$path")"
	ln -sf "$root/.stub" "$path"
done

# Used by the command table reader (confed.c) besides the table's own.
ln -sf /usr/bin/sort usr/bin/sort
ln -sf /usr/bin/comm usr/bin/comm

# What the install copies (sources.conf): empty directories and files.
while read -r path; do
	case $path in
	/COPYRIGHT|*/Makefile)
		mkdir -p "$(dirname ".$path")"
		touch ".$path"
		;;
	/*)			# /bin, /sbin, ... already hold the stubs
		mkdir -p ".$path"
		;;
	esac
done < "$share/sources.conf"
mkdir -p etc var/log var/tmp boot
touch boot/boot1.efi var/run/dmesg.boot
