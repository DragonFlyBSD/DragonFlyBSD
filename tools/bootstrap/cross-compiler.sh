#!/bin/sh
# The driver and ld both need the sysroot even when invoked outside build.sh.
set -eu
bin=$(CDPATH= cd -P "$(dirname "$0")" && pwd)
prefix=${bin%/*}
export GCC_EXEC_PREFIX="$prefix/libexec/gcc120/"
tool=${0##*/}
case $tool in
ld|ld.bfd)
	exec "$prefix/libexec/binutils234/elf/ld.bfd" "--sysroot=$prefix/sysroot" "$@" ;;
*)
	exec "$prefix/libexec/gcc120/$tool" "--sysroot=$prefix/sysroot" \
	    "-B$prefix/libexec/gcc120/" "-B$bin/" "$@" ;;
esac
