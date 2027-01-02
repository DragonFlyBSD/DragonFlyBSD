#!/bin/sh
# Bootstrap the in-tree bmake with the host C compiler.
set -eu
[ "$#" -eq 2 ] || { echo "usage: $0 objdir arch" >&2; exit 1; }
root=$(CDPATH= cd -P "$(dirname "$0")/../.." && pwd)
mkdir -p "$1"
objdir=$(CDPATH= cd -P "$1" && pwd)
# Recursive builds invoke make by name.  Preserve unrelated tools.
if [ -e "$objdir/make" ] || [ -L "$objdir/make" ]; then
	if [ ! -L "$objdir/make" ] || [ "$(readlink "$objdir/make")" != bmake ]; then
		echo "$objdir/make already exists" >&2
		exit 1
	fi
fi
cd "$root/contrib/bmake"
config="$(uname -s) $2 ${HOST_CC:?}"
if [ -x "$objdir/bmake" ] && [ -L "$objdir/make" ] &&
    [ -f "$objdir/bmake.config" ] && [ "$(cat "$objdir/bmake.config")" = "$config" ]; then
	newer=$(find . "$root/usr.bin/bmake/config.h" "$root/sys/sys/param.h" \
	    "$root/tools/bootstrap/bmake.sh" -type f -newer "$objdir/bmake" -print)
	[ -n "$newer" ] || [ "$HOST_CC" -nt "$objdir/bmake" ] || exit 0
fi
. ./VERSION
version=$(awk '$1 == "#define" && $2 == "__DragonFly_version" {
	print $3
	exit
}' "$root/sys/sys/param.h")
: "${version:?Missing __DragonFly_version}"
release=$((version / 100000)).$((version % 100000 / 100))
arch=$2
libs=
# Darwin deprecates vfork and lacks DragonFly's hw.machine_arch.
set -- -DMAKE_NATIVE "-DMAKE_MACHINE_ARCH=\"$arch\""
case "$(uname -s)" in
Darwin) set -- "$@" -DFORK_FUNCTION=fork ;;
Linux) set -- "$@" -D_GNU_SOURCE -include bsd/string.h; libs=-lbsd ;;
esac
# Keep the source list in sync with usr.bin/bmake/Makefile.
"${HOST_CC:?}" "$@" -I. -I"$root/usr.bin/bmake" \
    -DHAVE_CONFIG_H -DNO_PWD_OVERRIDE -DUSE_META \
    "-DMAKE_VERSION=\"$_MAKE_VERSION\"" \
    "-D_PATH_DEFSYSPATH=\"$root/share/mk\"" \
    "-DDFVER=\"$version\"" "-DOSREL=\"$release\"" \
    -o "$objdir/bmake.$$" \
    arch.c buf.c compat.c cond.c dir.c for.c hash.c job.c lst.c main.c \
    make.c make_malloc.c meta.c metachar.c parse.c str.c stresep.c suff.c \
    targ.c trace.c util.c var.c $libs
mv -f "$objdir/bmake.$$" "$objdir/bmake"
printf '%s\n' "$config" >"$objdir/bmake.config"
[ -L "$objdir/make" ] || ln -s bmake "$objdir/make"
