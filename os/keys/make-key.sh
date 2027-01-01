#!/bin/sh
# Makes the two halves of the key that updates are signed with: make-key.sh SECRET-FILE PUBLIC-FILE
# The secret half signs. Whoever has it can make updates that every radio trusts, so it never goes into the repository.
# The public half is built into OX62, and only lets a radio check a signature.
set -eu
for file in "$1" "$2"; do
	[ ! -e "$file" ] || { echo "$file is already there. Radios that trust it would refuse updates signed with a new one." >&2; exit 1; }
done
umask 077
# 50 years, because a radio that has not been updated for long still has to trust the next update.
openssl req -x509 -newkey rsa:4096 -noenc -days 18262 -subj "/CN=OX62 updates" -keyout "$1" -out "$2"
chmod 644 "$2"
