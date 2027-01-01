#!/bin/bash
# Who may write what, so that MCP can't transmit and one part can't break another: borders_test.sh SOURCE_FOLDER
set -u
wrong=0

# Prints the lines that are where they must not be.
look() { # SOURCE_FOLDER
    cd "$1/src" || exit 1
    # Only OnAir asks Radio to send, and only it plays to the air.
    grep -rnE '"ox62\.send"|radio_?(\(\))?\.send\(|"Radio", *Door::send|"start", *$|\{"why", "digital"\}, *\{"sound"' digital --include=*.cpp --include=*.hpp |
        grep -vE '^digital/(on_air\.cpp|tests/)'
    # Only Borrow takes the radio, and Digital's own tune() turns it.
    grep -rnE '\.listen\("(borrow|give_back|tune|mode|band|vfo|filter|receive)"' digital --include=*.cpp --include=*.hpp |
        grep -vE '^digital/(borrow\.cpp|([a-z]+/)?tests/)'
    # The decoders are programs that can also make a signal. The words that ask for one are only in the senders'
    # files, so nothing that MCP can reach has them.
    grep -rnE '"(render|pack)\b|\b(render|pack) *\\n' digital mcp web online --include=*.cpp --include=*.hpp 2>/dev/null |
        grep -vE '^digital/(tests/|[a-z]+/([a-z0-9_]*_)?sender\.cpp|[a-z]+/tests/)'
    # The four parts don't know each other.
    for part in turns contacts text pictures; do
        grep -rnE '#include "([^"]*/)?(turns|contacts|text|pictures)/' "digital/$part" | grep -vE "\"(digital/)?$part/"
    done
}

found=$(look "$1")
[ -z "$found" ] || { echo "This belongs somewhere else:" && echo "$found" && wrong=1; }

# The same with one of each planted, so that a pattern that finds nothing any more is noticed.
dir=$(mktemp -d)
trap 'rm -rf "$dir"' EXIT
mkdir -p "$dir/src/digital"/{turns,contacts,text,pictures} "$dir/src/mcp"
echo 'Player p(loop, "ox62.send", 12000, fill);' >"$dir/src/digital/text/a.cpp"
echo '    radio_.send("hold", {{"id", id}});' >"$dir/src/digital/turns/b.cpp"
echo '    radio.listen("borrow", {});' >"$dir/src/digital/c.cpp"
echo 'child.write("render 1\n");' >"$dir/src/digital/turns/ft8_reader.cpp"
echo 'child.write("render 1\n");' >"$dir/src/digital/turns/ft8_sender.cpp" # this one is fine
echo 'ask("pack CQ");' >"$dir/src/mcp/d.cpp"
echo '#include "digital/turns/reader.hpp"' >"$dir/src/digital/text/e.cpp"
planted=$(look "$dir")
[ "$(echo "$planted" | wc -l)" = 6 ] || { echo "Of the 6 that were planted this was found:" && echo "$planted" && wrong=1; }
exit $wrong
