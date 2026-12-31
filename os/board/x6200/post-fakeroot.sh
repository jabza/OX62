#!/bin/sh
# No program may run with more rights than the one who starts it, so nobody can become root that way.
set -eu
find "$1" -type f -perm /6000 -exec chmod ug-s {} +
