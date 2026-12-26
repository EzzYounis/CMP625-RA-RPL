#!/usr/bin/env bash
set -eu
cd "$(dirname "$0")"
python3 - <<'PY'
from zipfile import ZipFile, ZIP_DEFLATED
files = """__main__.py Factory.ned FactoryApp.cc Gate.h Policy.h
Stock.cc V1.cc V2.cc V3.cc RA.cc omnetpp.ini launch.sh study.py
test.cpp.in testpaths.py checkRA.cpp.in gatecheck.cpp.in
replay.cpp.in replay.py NOTICE README.md""".split()
with ZipFile('CMP625_RA.zip', 'w', ZIP_DEFLATED) as archive:
    for name in files:
        archive.write(name)
print('Created CMP625_RA.zip')
PY
