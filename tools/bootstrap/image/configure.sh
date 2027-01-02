#!/bin/sh
# Standalone guest root disk with no network or extra login terminals.
set -eu
cd "$1/etc"
printf '%s\t/\tufs\trw\t1 1\nproc\t/proc\tprocfs\trw\t0 0\n' "$2" >fstab
printf '%s\n' 'hostname="crossworld.localdomain"' 'sshd_enable="NO"' \
    'sendmail_enable="NONE"' 'dumpdev="NO"' 'blanktime="NO"' >rc.conf
awk '/^console[[:space:]]/ {print "console\t\"/usr/libexec/getty Pc\"\tcons25\ton secure"; next}
    !/^#/ {sub(/[[:space:]]on[[:space:]]/, " off ")} {print}' ttys >ttys.new
mv ttys.new ttys
