#!/usr/bin/env python3
"""Validate fresh Neptune binaries and assemble dist and device artifact trees."""
import argparse
import shutil
import struct
from pathlib import Path

from check_hh3 import check
import package_exword

TESTS = (
    'mmtest mmrotest vmtest nativevm mmreuse mmstress obtest evtest pooltest '
    'iotest proctest procnext procfinal rofault gonefault'
).split()
ROOT_FILES = ('neptune.hh3', 'neptune.d01', 'ntos_sh.d01', 'NEPTUNE.IMG',
              'UPDADN2.BIN', 'qemu.bin')
XFILES = ('NEPTUNE.IMG', *(name + '.exe' for name in TESTS))


def require(condition, message):
    if not condition:
        raise ValueError(message)


def image(path):
    raw = path.read_bytes()
    require(len(raw) >= 8, f'{path}: truncated image')
    magic, count = struct.unpack_from('>II', raw)
    end = 8 + count * 64
    require(magic == 0x4e494d47 and count and end <= len(raw),
            f'{path}: invalid big-endian image directory')
    names = set()
    for i in range(count):
        name, offset, size = struct.unpack_from('>56sII', raw, 8 + i * 64)
        name = name.split(b'\0', 1)[0].decode('ascii')
        require(name.startswith('\\') and offset >= end and offset % 32 == 0
                and size > 0 and offset + size <= len(raw),
                f'{path}: invalid entry {name!r}')
        names.add(name.lower())
    for name in ('ntoskrnl.exe', 'ntdll.dll', 'smss.exe', 'cmd.exe'):
        require('\\windows\\system32\\' + name in names,
                f'{path}: missing {name}')
    return raw, names


def d01(path, module):
    raw = path.read_bytes()
    require(128 < len(raw) <= 0x20000 and raw[:16] == b'CASIODICPLUGIN10'
            and raw[16:22].rstrip(b'\0') == module,
            f'{path}: invalid D01 header or size')
    return raw[128:]


def check_updadn2(build):
    # The bare-boot linker uses image_notc.o, not the CP400/QEMU image.
    source = build / 'notc' / 'NEPTUNE.IMG'
    require(source.is_file(), f'missing UPDADN2 image: {source}')
    raw, names = image(source)
    require(not any(name.startswith('\\tc\\') for name in names),
            f'{source}: UPDADN2 image must not contain the C toolchain')
    bare = (build / 'UPDADN2.BIN').read_bytes()
    require(bare.startswith(b'CASIO CY10x ADDIN MODULE FOR RELEASE ROM\0'),
            'UPDADN2: invalid CASIO header')
    require(raw in bare, f'UPDADN2: embedded image does not match {source}')
    return source


def copy(src, dest):
    require(src.is_file() and src.stat().st_size > 0, f'missing or empty: {src}')
    dest.parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(src, dest)


def package(build, dist, artifacts):
    # Validate everything before changing either output directory.
    for name in ROOT_FILES:
        require((build / name).is_file() and (build / name).stat().st_size > 0,
                f'missing or empty: {build / name}')
    for name in XFILES:
        require((build / 'exword' / name).is_file() and
                (build / 'exword' / name).stat().st_size > 0,
                f'missing or empty: {build / "exword" / name}')
    check((build / 'neptune.hh3').read_bytes(), 4096)
    full, full_names = image(build / 'NEPTUNE.IMG')
    small, small_names = image(build / 'exword' / 'NEPTUNE.IMG')
    require(len(small) < len(full), 'EX-word image must be smaller than full image')
    for name in TESTS:
        require('\\tests\\' + name + '.exe' in full_names,
                f'full image missing {name}')
        require('\\tests\\' + name + '.exe' not in small_names,
                f'EX-word image unexpectedly contains {name}')
    body = d01(build / 'neptune.d01', b'neptu')
    require(body == d01(build / 'ntos_sh.d01', b'ntosh'),
            'D01 variants must differ only in module header')
    for name in ('stage1_a8500.bin', 'stage1_d6600.bin'):
        stage = build / name
        if stage.exists():
            require(stage.stat().st_size > 0 and stage.read_bytes() in body,
                    f'D01 is missing {name}')
    bare_image = check_updadn2(build)
    require(full in (build / 'qemu.bin').read_bytes(), 'QEMU embedded image missing')

    # Keep only the two tracked documentation files; replace generated binaries.
    dist.mkdir(parents=True, exist_ok=True)
    for name in ROOT_FILES:
        copy(build / name, dist / name)
    copy(bare_image, dist / 'notc' / 'NEPTUNE.IMG')
    if (dist / 'exword').exists():
        shutil.rmtree(dist / 'exword')
    for name in XFILES:
        copy(build / 'exword' / name, dist / 'exword' / name)
    if artifacts.exists():
        shutil.rmtree(artifacts)
    copy(dist / 'neptune.hh3', artifacts / 'cp400/neptune.hh3')
    copy(dist / 'NEPTUNE.IMG', artifacts / 'cp400/Neptune/NEPTUNE.IMG')
    # NTOSH is an update for an already-installed add-in, not an installer.
    target = artifacts / 'exword-ntosh'
    copy(dist / 'ntos_sh.d01', target / 'ntos_sh.d01')
    for name in XFILES:
        copy(dist / 'exword' / name, target / name)
    # The transfer tool installs a flat, five-character application directory.
    # Firmware subsequently exposes its files in NEPTU/_CONTENT.
    for region in package_exword.REGIONS:
        target = dist / 'exword' / region / package_exword.APPID
        package_exword.package(target, region, dist / 'neptune.d01',
                               dist / 'exword', XFILES)
        upload = artifacts / ('exword-' + region) / package_exword.APPID
        shutil.copytree(target, upload)
        package_exword.check(upload, region, dist / 'neptune.d01',
                             dist / 'exword', XFILES)
    copy(dist / 'UPDADN2.BIN', artifacts / 'updadn2' / 'UPDADN2.BIN')
    copy(dist / 'notc' / 'NEPTUNE.IMG', artifacts / 'updadn2' / 'NEPTUNE.IMG')
    copy(dist / 'qemu.bin', artifacts / 'qemu/qemu.bin')
    print(f'Validated full image ({len(full)} bytes), EX-word image ({len(small)} bytes), and boot loaders.')
    print(f'Distribution: {dist}; device artifacts: {artifacts}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--build', type=Path, default=Path('build'))
    parser.add_argument('--dist', type=Path, default=Path('dist'))
    parser.add_argument('--artifacts', type=Path, default=Path('build/artifacts'))
    args = parser.parse_args()
    package(args.build, args.dist, args.artifacts)


if __name__ == '__main__':
    main()
