#!/usr/bin/env python3
"""Writes words.inc: what LoTW calls each mode and band, and which satellites it knows.

It comes from config.xml, which TrustedQSL brings and fetches anew (https://lotw.arrl.org/lotw/config.tq6, a
packed config.xml). When LoTW knows a new mode:
    python3 -I make_words.py config.xml > words.inc
"""
import sys
import xml.etree.ElementTree as ET

# TrustedQSL takes these three bands from a little lower than its own table says.
LOWER = {10100: 10000, 18068: 18000, 24890: 24000}

root = ET.parse(sys.argv[1]).getroot()


def part(name):
    return root if root.tag == name else next(root.iter(name))


def said(element, name):
    return (element.get(name) or '').strip()


modes = {e.text.strip() for e in part('modes')}
to = {name: name for name in modes}
for e in part('adifmap'):
    lotw, other = said(e, 'mode'), (e.text or '').strip()
    mode, submode = said(e, 'adif-mode') or other, said(e, 'adif-submode')
    if lotw:
        to.update({name: lotw for name in (mode, submode, other) if name})
        if submode:
            to[mode + '%' + submode] = lotw

print("// Made by make_words.py from TrustedQSL's config.xml, version %s.%s. Its licence:" %
      (part('tqslconfig').get('majorversion'), part('tqslconfig').get('minorversion')))
print('// licences/LICENSE-TrustedQSL-BSD.txt. Copyright (C) 2001-2015 American Radio Relay League, Inc.')
print('constexpr struct { const char *adif, *lotw; } lotw_modes[] = {')
for name in sorted(to):
    if to[name] in modes:
        print('    {"%s", "%s"},' % (name, to[name]))
print('};')
print('constexpr struct { const char* name; double low, high; } lotw_bands[] = {  // MHz')
for e in part('bands'):
    low, high = int(e.get('low')), int(e.get('high')) or 10**12
    in_mhz = 1000 if e.get('spectrum') == 'HF' else 1
    print('    {"%s", %.10g, %.10g},' % (e.text.strip(), LOWER.get(low, low) / in_mhz, high / in_mhz))
print('};')
for name, tag in (('ways', 'propmodes'), ('satellites', 'satellites')):
    print('constexpr const char* lotw_%s[] = {' % name)
    for e in part(tag):
        print('    "%s",' % e.get('name'))
    print('};')
