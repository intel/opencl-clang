"""Edits the auto-PCH file of a cache directory.

Usage: edit-cache.py DIR ACTION
  save    save a copy of the file
  same    check that the file is the same as the saved copy
  empty   truncate the file to 0 bytes
  short   truncate the file to 10 bytes, less than the checksum
  flip    flip a byte in the middle of the file
"""

import glob
import os
import sys


directory, action = sys.argv[1:3]
files = [f for f in glob.glob(os.path.join(directory, "llvmcache-autopch-*"))
         if not f.endswith(".tmp")]
assert len(files) == 1, files
saved = directory + ".saved"
data = bytearray(open(files[0], "rb").read())

if action == "save":
    open(saved, "wb").write(data)
elif action == "same":
    assert data == open(saved, "rb").read(), "the cache file differs"
else:
    if action == "empty":
        data = b""
    elif action == "short":
        data = data[:10]
    elif action == "flip":
        data[len(data) // 2] ^= 0xFF
    else:
        sys.exit("unknown action " + action)
    open(files[0], "wb").write(data)
