# Expand the four distribution trees into one makefs -F specification.
function tree(name,    file, line, child, status) {
	file = "etc/mtree/BSD." name ".dist"
	while ((status = getline line < file) > 0) {
		if (name != "root" && (line == "." || line == ".."))
			continue
		# Mirror distrib-dirs chflags on the first level of each tree.
		if (name != "include" && line ~ /^    [^ .#]/) {
			if (line ~ / flags=/)
				sub(/ flags=/, " flags=xlink,", line)
			else
				line = line " flags=xlink"
		}
		print line
		if ((name == "root" && line ~ /^    (usr|var) /) ||
		    (name == "usr" && line ~ /^    include /)) {
			child = substr(line, 5)
			sub(/ .*/, "", child)
			tree(child)
			print "/set type=dir uname=root gname=wheel mode=0755"
		}
	}
	if (status < 0) {
		print "Cannot read " file > "/dev/stderr"
		exit 1
	}
	close(file)
}
BEGIN { tree("root") }
