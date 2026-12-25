#!/bin/sh
# SPDX-License-Identifier: BSD-2-Clause
# Copyright (c) 2026 Kyle Evans <kevans@FreeBSD.org>
# Adapted from FreeBSD tests/sys/kern/binmisc_test.sh. Run as root.
set -eu
tmp=$(mktemp -d)
name=binmisc_${tmp##*.}
magic='\x01BMT'
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
printf '\001BMT' >image
chmod +x image
cp /bin/echo echo
binmiscctl add "$name" -i '/bin/echo one ##two #a#a' -m "$magic" -s 4
trap 'binmiscctl remove "$name"; rm -rf "$tmp"' EXIT
binmiscctl enable "$name"
test "$(./image arg1)" = 'one #two ./image./image ./image arg1'
binmiscctl disable "$name"
binmiscctl lookup "$name" >entry
grep -q '^flags: *$' entry

restricted()
{
	sh -ec 'setcaps restricted_root >/dev/null; exec binmiscctl "$@"' sh "$@"
}
denied()
{
	if restricted "$@" 2>err; then
		echo "restricted root unexpectedly allowed to $1" >&2
		exit 1
	fi
	grep -q 'Insufficient privileges' err
}
restricted lookup "$name" >/dev/null
restricted list >/dev/null
denied enable "$name"
denied disable "$name"
denied remove "$name"
denied add "$name" -i /bin/echo -m "$magic" -s 4
binmiscctl remove "$name"
trap 'rm -rf "$tmp"' EXIT
if binmiscctl add "$name" -i ./echo -m "$magic" -s 4 -p 2>err; then
	binmiscctl remove "$name"
	exit 1
fi
grep -q 'Invalid interpreter' err
binmiscctl add "$name" -i "$PWD/echo" -m "$magic" -s 4 -ep
trap 'binmiscctl remove "$name"; rm -rf "$tmp"' EXIT
mv echo moved
test "$(./image)" = './image'
