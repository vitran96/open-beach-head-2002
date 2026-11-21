#!/usr/bin/env python3
"""Walk out/assets and print TSV: path,size,ext,sha256,file(1),first16hex. Usage: python3 -I inventory.py [root]"""
import hashlib, os, subprocess, sys
root = sys.argv[1] if len(sys.argv) > 1 else "out/assets"
print("path\tsize\text\tsha256\tfile\thead16")
for d, _, fs in sorted(os.walk(root)):
    for f in sorted(fs):
        p = os.path.join(d, f)
        b = open(p, "rb").read()
        ft = subprocess.run(["file", "-b", p], capture_output=True, text=True).stdout.strip()
        print("\t".join([os.path.relpath(p, root), str(len(b)), os.path.splitext(f)[1].lower(),
                         hashlib.sha256(b).hexdigest(), ft, b[:16].hex()]))
