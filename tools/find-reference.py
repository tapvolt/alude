"""Prepare inputs or inspect a separate DOS capture. Never run FIND or ALUDE."""

import argparse
from pathlib import Path
import re


INPUTS = {
    'MATCH': b'Amiga one\r\nother\r\namiga\r\nTwo Amiga Amiga\r\nAmiga one\r\n',
    'MISS': b'amiga\r\n',
    'EMPTY': b'',
    'LAST': b'Amiga',
}
TAIL = b'\x06 Amiga\r'  # PSP:0080 through the uncounted CR


def prepare(directory):
    directory.mkdir(mode=0o700)  # Never reuse old outputs or status files.
    for case, data in INPUTS.items():
        (directory / f'{case}.IN').write_bytes(data)


def read_record(path):
    if path.is_symlink() or not path.is_file():
        raise ValueError(f'{path.name}: missing or not a regular file')
    with path.open('rb') as stream:
        data = stream.read(4097)
    if len(data) > 4096:
        raise ValueError(f'{path.name}: over 4096 bytes; inspect separately')
    return data


def report(directory):
    for case, expected in INPUTS.items():
        data = read_record(directory / f'{case}.IN')
        tail = read_record(directory / f'{case}.PSP')
        output = read_record(directory / f'{case}.OUT')
        status = read_record(directory / f'{case}.RC')
        if data != expected:
            raise ValueError(f'{case}.IN: unexpected input {data.hex(" ")}')
        if tail != TAIL:
            raise ValueError(f'{case}.PSP: unexpected tail {tail.hex(" ")}')
        if not re.fullmatch(rb'[0-9]{1,3}(?:\r?\n)?', status) or int(status) > 255:
            raise ValueError(f'{case}.RC: expected a decimal exit byte')
        print(f'{case}: exit {int(status)}')
        for name, value in [('PSP', tail), ('stdin', data), ('stdout', output)]:
            print(f'  {name} ({len(value)} bytes): {value.hex(" ")}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=['prepare', 'report'])
    parser.add_argument('directory', type=Path, help='external capture directory')
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    directory = args.directory.resolve()
    if directory == root or root in directory.parents:
        parser.error('keep the capture outside the checkout')
    try:
        if args.action == 'prepare':
            prepare(directory)
        else:
            report(directory)
    except (OSError, ValueError) as error:
        parser.error(str(error))
