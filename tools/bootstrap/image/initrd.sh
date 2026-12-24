#!/bin/sh
# Assemble the installed rescue hard links and the initrd/etc and oinit trees.
set -eu
makefs=$1
root=$2
mkdir -p "$root/new_root" "$root/dev" "$root/mnt" "$root/usr" "$root/var"
ln -s bin "$root/sbin"
ln -s ../bin "$root/usr/bin"
ln -s ../bin "$root/usr/sbin"
ln -s var/tmp "$root/tmp"
ln "${DESTDIR:?}"/rescue/* "$root/bin/"
for file in sbin/oinit bin/sh etc/rc; do
	test -x "$root/$file"
done
image="$DESTDIR/boot/kernel/initrd.img"
spec=$(mktemp)
trap 'rm -f "$spec"' EXIT
sh "${0%/*}/metalog.sh" "${makefs%/*}/mtree" "$root" "${METALOG:?}" "./${root##*/}" >"$spec"
"$makefs" -F "$spec" -t ffs -o version=1,minfree=0 -s 15m "$image" "$root"
gzip -nf "$image"
chmod 444 "$image.gz"
