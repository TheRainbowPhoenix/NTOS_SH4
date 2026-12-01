#!/usr/bin/env python3
"""Regression tests for the actual EX-word regional transfer directory."""
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from package_exword import package, check, REGIONS
from package_dist import XFILES

with tempfile.TemporaryDirectory() as tmp:
    root = Path(tmp)
    d01 = root / 'neptune.d01'
    d01.write_bytes(b'CASIODICPLUGIN10neptn\0' + bytes(106) + b'code')
    payload = root / 'payload'
    payload.mkdir()
    for name in XFILES:
        (payload / name).write_bytes(name.encode())
    for region, html in (
        ('jp', {'diction.htm', 'infodp5.htm', 'infogt5.htm'}),
        ('cn', {'diction.htm', 'infdpcn3.htm', 'infgtcn3.htm'}),
    ):
        folder = root / region / 'NEPTN'
        package(folder, region, d01, payload, XFILES)
        assert {p.name for p in folder.iterdir()} == html | set(XFILES) | {'neptune.d01', 'fileinfo.cji'}
        assert (folder / 'fileinfo.cji').read_bytes() == b''
        for name in html:
            data = (folder / name).read_bytes()
            assert b'\r\n' in data and b'\n' not in data.replace(b'\r\n', b'')
            assert b'@APP' not in data
        dp = 'infodp5.htm' if region == 'jp' else 'infdpcn3.htm'
        gt = 'infogt5.htm' if region == 'jp' else 'infgtcn3.htm'
        assert b'id="NEPTN"' in (folder / dp).read_bytes()
        assert b'addin="ON,neptune.d01"' in (folder / gt).read_bytes()
        assert b'<title>Neptune</title>' in (folder / 'diction.htm').read_bytes()
        (folder / dp).unlink()
        try:
            check(folder, region, d01, payload, XFILES)
        except ValueError:
            pass
        else:
            raise AssertionError('missing regional metadata accepted')
        package(folder, region, d01, payload, XFILES)
        (folder / 'fileinfo.cji').write_bytes(b'bad')
        try:
            check(folder, region, d01, payload, XFILES)
        except ValueError:
            pass
        else:
            raise AssertionError('invalid fileinfo.cji accepted')
        package(folder, region, d01, payload, XFILES)
print('PASS: JP/CN NEPTN layout, CRLF metadata, module ID, flat payload and failure checks')
