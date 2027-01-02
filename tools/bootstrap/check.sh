#!/bin/sh
# Check the host without creating an object directory.
set -eu
failed=0
require() {
	if ! command -v "$2" >/dev/null; then
		echo "build.sh: $1 not found: $2" >&2
		failed=1
	fi
}
host=$(uname -s)
echo "Host: $host $(uname -m)"
case $host in
DragonFly) require make make; exit "$failed" ;;
Darwin|Linux) ;;
*) echo "Unsupported build host: $host" >&2; exit 1 ;;
esac
require HOST_CC "${HOST_CC:-gcc-12}"
require HOST_CXX "${HOST_CXX:-g++-12}"
for tool in awk sed grep sort find xargs m4 tar gzip; do
	require command "$tool"
done
set -- -lz
if [ "$host" = Linux ]; then
	set -- "$@" -lbsd -lmd -ltirpc
	require command pkg-config
	if command -v pkg-config >/dev/null; then
		for lib in libbsd-overlay libmd libtirpc zlib; do
			pkg-config --print-errors --exists "$lib" || failed=1
		done
	fi
	require command lex
fi
[ "$failed" = 0 ] || exit 1
# A compiler on PATH may lack the SDK or the libraries used by host tools.
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
if ! echo 'int main(void) { return 0; }' | "${HOST_CC:-gcc-12}" -x c - -o "$work/c" "$@"; then
	echo "build.sh: HOST_CC could not link a host program with $*" >&2
	exit 1
fi
if ! echo 'int main() { return 0; }' | "${HOST_CXX:-g++-12}" -x c++ - -o "$work/cxx"; then
	echo "build.sh: HOST_CXX could not link a host program" >&2
	exit 1
fi
echo "Host compiler and dependency checks passed."
