#!/usr/bin/env python3
"""Build nids.json (NID -> name) for prxdis.py from psplibdoc XML files.

usage: nidb.py OUT.json ROOT...   (each ROOT is searched recursively for *.xml)
The XML files are not part of this repository; see README.md.
"""
import sys, os, re, json
db = {}
pat = re.compile(r'<NID>\s*(0x[0-9A-Fa-f]+)\s*</NID>\s*<NAME>\s*([^<]+?)\s*</NAME>')
for root in sys.argv[2:]:
    for dp, _, fs in os.walk(root):
        for f in fs:
            if f.endswith('.xml'):
                t = open(os.path.join(dp, f), encoding='latin-1').read()
                for nid, name in pat.findall(t):
                    n = int(nid, 16)
                    if not name.startswith(('sub_', 'unk_')) or n not in db:
                        db.setdefault('%08x' % n, name)
json.dump(db, open(sys.argv[1], 'w'))
print(len(db))
