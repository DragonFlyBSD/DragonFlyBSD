#!/bin/sh
# Install host executables and a separate target sysroot.
set -eu
tools=$1 world=$2 rtld=$3 dest=$4
case $dest in /*) ;; *) echo "DESTDIR must be absolute" >&2; exit 1 ;; esac
test -f "$world/.libraries_done" && test -x "$rtld" || {
	echo "Run buildcrossworld before installcrossworld" >&2; exit 1
}
mkdir -p "$dest"
dest=$(CDPATH= cd -P "$dest" && pwd)
case $dest in /|"$tools"|"$tools"/*|"$world"|"$world"/*)
	echo "Invalid crossworld destination: $dest" >&2; exit 1 ;;
esac
support=$(dirname "$0")
sysroot=$dest/sysroot
mkdir -p "$dest/bin" "$sysroot/libexec"
tmp=$(mktemp -d "$dest/.install.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
# tar preserves hard links and replaces old symlinks on a second install.
tar -cf "$tmp/files" -C "$tools/usr" libexec/gcc120 libexec/binutils234
tar -xf "$tmp/files" -C "$dest"
tar -cf "$tmp/files" -C "$world" lib usr/include usr/lib usr/libdata/gcc120
tar -xf "$tmp/files" -C "$sysroot"
install -m 555 "$rtld" "$sysroot/libexec/ld-elf.so.2"
# bsd.lib.mk makes absolute links from usr/lib to the build tree's lib.
for link in "$sysroot"/usr/lib/*.so "$sysroot"/usr/lib/priv/*.so; do
	[ -L "$link" ] || continue
	path=$(readlink "$link")
	case $path in "$world"/*)
		up=../..
		[ "${link%/*}" = "$sysroot/usr/lib" ] || up=../../..
		ln -sf "$up/${path#"$world"/}" "$link" ;;
	esac
done
gcc=$dest/libexec/gcc120
"$tools/usr/libexec/gcc120/gcc" -dumpspecs >"$tmp/builtins"
awk -v world="$world" -f "$support/crossworld-specs.awk" "$tmp/builtins" >"$tmp/specs"
install -m 444 "$tmp/specs" "$gcc/specs"
for binary in "$dest"/libexec/binutils234/elf/*; do
	tool=${binary##*/}
	ln -sf "../libexec/binutils234/elf/$tool" "$dest/bin/$tool"
done
for tool in cc gcc c++ g++ cpp ld ld.bfd; do
	rm -f "$dest/bin/$tool"
	install -m 555 "$support/cross-compiler.sh" "$dest/bin/$tool"
done
