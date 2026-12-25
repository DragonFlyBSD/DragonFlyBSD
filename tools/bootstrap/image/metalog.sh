#!/bin/sh
# Merge the installed attributes with the surviving paths in the image.
set -eu
mtree=$1
root=$2
log=$3
prefix=${4:-.}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
export LC_ALL=C
"$mtree" -cn -k type,link -p "$root" >"$tmp/tree"
"$mtree" -C -k type,link -f "$tmp/tree" >"$tmp/paths"
if [ -n "${5-}" ]; then
	"$mtree" -N "${0%/*}/../../../etc" -C -k type,uid,gid,mode,flags \
	    -f "$5" >"$tmp/dirs"
else
	: >"$tmp/dirs"
fi
awk -v prefix="$prefix" '
# The distribution owns directory attributes including xlink.
FILENAME == ARGV[1] { dirs[$1] = 1; print; next }
FILENAME == ARGV[2] {
	if ($1 == prefix || index($1, prefix "/") == 1) {
		$1 = "." substr($1, length(prefix) + 1)
		record[$1] = $0
		kind[$1] = $2
	}
	next
}
$1 in dirs { next }
# Preserve the current link target if a script replaced a symlink.
{ print ($2 == kind[$1] && $2 != "type=link") ? record[$1] : $0 }
' "$tmp/dirs" "$log" "$tmp/paths"
