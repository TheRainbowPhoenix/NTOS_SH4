#!/usr/bin/env python3
"""Stage the flat NEPTN EX-word transfer directory for JP and CN.

Metadata format follows fxsdk-exword's PackageEXWORD.cmake and the
exword-xd-a8500-TEST HTML templates. See config/exword/README.md.
"""
import shutil
from pathlib import Path

APPID = 'NEPTN'
TITLE = 'Neptune'
MODULE = 'neptune.d01'
REGIONS = {
    'jp': ('diction.htm', 'infodp5.htm', 'infogt5.htm'),
    'cn': ('diction.htm', 'infdpcn3.htm', 'infgtcn3.htm'),
}
TEMPLATES = Path(__file__).resolve().parents[1] / 'config' / 'exword'


def metadata(region):
    source = TEMPLATES / ('ja' if region == 'jp' else region)
    files = {'fileinfo.cji': b''}
    for name in REGIONS[region]:
        text = (source / name).read_text(encoding='ascii')
        text = text.replace('@APPTITLE', TITLE).replace('@APPID', APPID)
        text = text.replace('@APPMOD', MODULE)
        if '@APP' in text:
            raise ValueError(f'unexpanded metadata in {name}')
        files[name] = text.replace('\n', '\r\n').encode('ascii')
    return files


def check(folder, region, d01, payload, names):
    if folder.name != APPID:
        raise ValueError(f'wrong EX-word directory: {folder}')
    expected = metadata(region)
    expected[MODULE] = d01.read_bytes()
    if expected[MODULE][:22] != b'CASIODICPLUGIN10neptn\0':
        raise ValueError('NEPTN module ID/header mismatch')
    for name in names:
        expected[name] = (payload / name).read_bytes()
    if {p.name for p in folder.iterdir()} != set(expected):
        raise ValueError(f'{folder}: incorrect regional contents')
    for name, data in expected.items():
        path = folder / name
        if not path.is_file() or path.read_bytes() != data:
            raise ValueError(f'{path}: wrong contents')
        if not data and name != 'fileinfo.cji':
            raise ValueError(f'{path}: empty file')


def package(folder, region, d01, payload, names):
    if folder.name != APPID:
        raise ValueError(f'wrong EX-word directory: {folder}')
    if folder.exists():
        shutil.rmtree(folder)
    folder.mkdir(parents=True)
    for name, data in metadata(region).items():
        (folder / name).write_bytes(data)
    shutil.copyfile(d01, folder / MODULE)
    for name in names:
        shutil.copyfile(payload / name, folder / name)
    check(folder, region, d01, payload, names)
