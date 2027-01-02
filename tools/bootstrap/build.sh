#!/bin/sh
# Build stage zero outside the directories cleaned by buildworld.
set -eu
root=$(CDPATH= cd -P "$(dirname "$0")/../.." && pwd)
prefix=${MAKEOBJDIRPREFIX:-/usr/obj}
case "$prefix" in /*) ;; *) echo "MAKEOBJDIRPREFIX must be absolute" >&2; exit 1 ;; esac
bin="$prefix/bootstrap$root/bin"
compiler() {
	command -v "$2" || { echo "build.sh: $1 not found: $2" >&2; exit 1; }
}
HOST_CC=$(compiler HOST_CC "${HOST_CC:-gcc-12}")
HOST_CXX=$(compiler HOST_CXX "${HOST_CXX:-g++-12}")
case "$root$prefix$HOST_CC$HOST_CXX" in
*"'"*) echo "Single quotes in build paths are unsupported" >&2; exit 1 ;;
esac
arch=$(uname -m)
[ "$arch" != arm64 ] || arch=aarch64
# An explicit prefix can point to a tree last used on a different host.
if [ -f "$bin/bmake.config" ]; then
	read -r os cpu cc <"$bin/bmake.config"
	if [ "$os $cpu" != "$(uname -s) $arch" ]; then
		echo "build.sh: $prefix contains $os $cpu tools; set MAKEOBJDIRPREFIX" >&2
		exit 1
	fi
fi
HOST_CC=$HOST_CC sh "$root/tools/bootstrap/bmake.sh" "$bin" "$arch"
# Makefile.inc1 checks the build CPU before entering buildworld.
cat >"$bin/sysctl" <<END
#!/bin/sh
if [ "\$#" -eq 2 ] && [ "\$1" = -n ] && [ "\$2" = hw.machine_arch ]; then
	echo "$arch"
else
	exec /usr/sbin/sysctl "\$@"
fi
END
chmod +x "$bin/sysctl"
hostpath=$bin
[ "$(uname -s)" != Linux ] || hostpath=$root/tools/bootstrap/linux:$bin
cat >"$bin/dfmake" <<END
#!/bin/sh
set -eu
export MAKEOBJDIRPREFIX='$prefix'
export MAKESYSPATH='$root/tools/bootstrap/mk:$root/share/mk'
export HOST_CC='$HOST_CC' HOST_CXX='$HOST_CXX'
export PATH='$hostpath':\$PATH
exec '$bin/bmake' "\$@"
END
chmod +x "$bin/dfmake"
echo "$bin/dfmake"
