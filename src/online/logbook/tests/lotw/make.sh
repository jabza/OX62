#!/bin/sh
# make.sh FOLDER: a made-up certificate for N0CALL, with a chain like the one that LoTW gives: a root, an
# authority, and the person's own. For the tests only, and no use for anything else.
# n0call.p12 has the password "made up". old.p12 has none and is locked the way TrustedQSL did it for years.
set -e
mkdir -p "$1"
cd "$1"
cat > chain.cnf <<X
oid_section = names
[names]
AROcallsign = 1.3.6.1.4.1.12348.1.1
[req]
distinguished_name = who
prompt = no
[who]
CN = Test only
[ca]
basicConstraints = critical,CA:TRUE
[person]
basicConstraints = critical,CA:FALSE
1.3.6.1.4.1.12348.1.2 = DER:323030302d30312d3031
1.3.6.1.4.1.12348.1.3 = DER:323033352d31322d3331
1.3.6.1.4.1.12348.1.4 = DER:323931
X
openssl req -x509 -newkey rsa:2048 -nodes -keyout root.key -out root.pem -days 3650 -subj "/CN=Test root" \
  -config chain.cnf -extensions ca
openssl req -newkey rsa:2048 -nodes -keyout ca.key -out ca.csr -subj "/CN=Test authority" -config chain.cnf
openssl x509 -req -in ca.csr -CA root.pem -CAkey root.key -set_serial 2 -days 3600 -extfile chain.cnf \
  -extensions ca -out ca.pem
openssl req -newkey rsa:1024 -nodes -keyout n0call.key -out n0call.csr -config chain.cnf \
  -subj "/AROcallsign=N0CALL/CN=Test person/emailAddress=nobody@example.com"
openssl x509 -req -in n0call.csr -CA ca.pem -CAkey ca.key -set_serial 3 -days 3000 -extfile chain.cnf \
  -extensions person -out n0call.pem
cat ca.pem root.pem > chain.pem
openssl pkcs12 -export -inkey n0call.key -in n0call.pem -certfile chain.pem -out n0call.p12 -passout "pass:made up"
openssl pkcs12 -export -legacy -inkey n0call.key -in n0call.pem -certfile chain.pem -out old.p12 -passout pass:
