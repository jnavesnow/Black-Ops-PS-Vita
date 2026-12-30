#!/bin/sh
# tools/entries.sh PAGE...: the numbers of a multiplayer page's buttons with their words, for WALK in tools/front.sh ("page #7")
cd "$(dirname "$0")/.."; for m in "$@"; do echo "== $m"; build/menus ${ZONES:-ui_mp,code_post_gfx_mp} $m 2>/dev/null | awk '/^  ITEM/{n=$2; ty=$0; sub(/.*type /,"",ty); sub(/ .*/,"",ty); nm=$3} /^    text \[/{if(ty==3||ty==6||ty==4||ty==10||ty==12||ty==11){t=$0; sub(/^ */,"",t); print "#" n, "type " ty, nm, substr(t,1,110)}} /^    dvar/{print "#" n, "type " ty, nm, substr($0,1,120)}'; done
