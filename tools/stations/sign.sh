#!/bin/sh
# Signs a station list, so that radios take it: sign.sh stations.db SECRET-KEY CERTIFICATE. It writes stations.db.sig.
# The key is the one that signs OX62's updates. See os/README.md.
set -eu
openssl cms -sign -binary -md sha256 -in "$1" -inkey "$2" -signer "$3" -outform DER -nosmimecap -out "$1.sig"
