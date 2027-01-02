#!/bin/sh
# Run the DragonFly build with native make or the in-tree bootstrap.
set -eu
CDPATH= cd -P "$(dirname "$0")"
case ${1-} in
-h|--help)
	cat <<'EOF'
Usage: sh build.sh [make options] [NAME=value ...] [target ...]
       sh build.sh --check
DragonFly uses native make. TARGET_ARCH defaults to the host CPU.
  sh build.sh -j8 TARGET_ARCH=x86_64 buildcrossworld
  sh build.sh TARGET_ARCH=x86_64 DESTDIR=/usr/cross/x86_64 installcrossworld
  sh build.sh -j8 TARGET_ARCH=x86_64 crossworld
  sh build.sh -j8 TARGET_ARCH=x86_64 buildworld
  sh build.sh TARGET_ARCH=x86_64 world-image
  sh build.sh -j8 TARGET_ARCH=x86_64 KERNCONF=X86_64_GENERIC buildkernel
  sh build.sh TARGET_ARCH=x86_64 uefi-image
crossworld installs to DESTDIR or the target-specific crossworld directory in obj.
On DragonFly, image targets use native install privileges.
Use a case-sensitive volume for sources, objects and image staging.
MAKEOBJDIRPREFIX defaults to ../obj/<OS>-<CPU> on cross hosts.
HOST_CC and HOST_CXX default to gcc-12 and g++-12 on cross hosts.
EOF
	exit 0 ;;
--check)
	[ "$#" -eq 1 ] || { echo "Usage: sh build.sh --check" >&2; exit 1; }
	exec sh tools/bootstrap/check.sh ;;
esac
case $(uname -s) in
DragonFly) make=make ;;
Darwin|Linux)
	# Keep native host binaries separate on shared source volumes.
	export MAKEOBJDIRPREFIX="${MAKEOBJDIRPREFIX:-$(dirname "$PWD")/obj/$(uname -s)-$(uname -m)}"
	export NO_ALTCOMPILER=yes
	make=$(sh tools/bootstrap/build.sh) ;;
*) echo "Unsupported build host: $(uname -s)" >&2; exit 1 ;;
esac
for target do
	case $target in
	buildcrossworld|installcrossworld|crossworld)
		[ "$make" != make ] || set -- -m "$PWD/share/mk" "$@"
		exec "$make" -f tools/bootstrap/mk/crossworld.mk "$@" ;;
	world-image|bios-image|uefi-image|modules-image)
		[ "$make" != make ] || exec make -m "$PWD/share/mk" -f Makefile.inc1 -f tools/bootstrap/mk/image.mk "$@" ;;
	esac
done
exec "$make" "$@"
