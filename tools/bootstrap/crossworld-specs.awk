# Start with all of this target's built-in specs, including its ELF interpreter.
# ld interprets -L=/path and the preprocessor interprets -idirafter =/path
# relative to --sysroot. GCC itself sysroots its startup-file prefixes.
/^\*[^:]+:$/ {
	section = $0
	print
	next
}
section == "*link:" {
	while ((offset = index($0, "-L" world "/")) != 0)
		$0 = substr($0, 1, offset - 1) "-L=" substr($0, offset + length(world) + 2)
}
section == "*startfile_prefix_spec:" { $0 = "/usr/lib/gcc120/ /usr/lib/" }
section == "*cpp_unique_options:" {
	$0 = $0 " %{!nostdinc:-nostdinc -idirafter =/usr/libdata/gcc120 -idirafter =/usr/include}"
}
section == "*cc1plus:" {
	$0 = $0 " %{!nostdinc:%{!nostdinc++:-isystem =/usr/include/c++/12.0 -isystem =/usr/include/c++/12.0/backward}}"
}
{ print; section = "" }
