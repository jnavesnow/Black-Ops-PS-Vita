#!/bin/bash
# tools/spv1.sh <file under engine/src> ...: my file merged with the campaign's code of build/x/jool, switch resolved, into build/x/v1 (.a = theirs without, .t = theirs with the campaign, .m = mine)
cd "$(dirname "$0")/.." || exit 1; export LC_ALL=C; J=build/x/jool/src; mkdir -p build/x/v1
U="-UKISAK_NX -UT5_POSIX -UKISAK_EXPERIMENTAL_SPLITSCREEN -UKISAK_64BIT -UOPENBLOPS_NO_STEAM_AUTH -UKISAK_LIVE -UKISAK_MP"
for f in "$@"; do o=build/x/v1/$(basename $f); c(){ tr -d '\r' | sed 's/[ 	]*$//'; echo; }
 c < engine/src/$f > $o.m; unifdef $U -UKISAK_SP $J/$f | c > $o.a; unifdef $U -DKISAK_SP $J/$f | c > $o.t; cp $o.m $o; git merge-file -L mine -L anc -L camp --diff3 $o $o.a $o.t 2>/dev/null
 printf "%-26s conflicts %2d  campaign adds %5d lines, changes/removes %4d\n" $(basename $f) $(grep -c '^<<<<<<< mine' $o) $(diff $o.a $o.t | grep -c '^>') $(diff $o.a $o.t | grep -c '^<'); done
