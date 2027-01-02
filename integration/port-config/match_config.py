"""Compare public configuration templates against a local NRO, read-only.
Python 3.11+. Only emits configuration names and network flag states.
No extraction, binary modification, network activity or title execution.
"""
import argparse
import mmap
from pathlib import Path
from check import settings

def matches(image, app):
    with image.open('rb') as stream:
        if stream.read(20)[16:20] != b'NRO0':
            raise ValueError('Missing NRO header')
        with mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as data:
            for name in ('katamari_switch_defaults.toml', 'katamari_switch.toml'):
                template = (app/name).read_text(encoding='utf-8').strip().encode()
                if len(template)<128:
                    raise ValueError('Incomplete public template')
                if all(data.find(candidate)<0 for candidate in
                       (template,template.replace(b'\n',b'\r\n'))):
                    return False
            return True

def report(image, app, sd):
    if not matches(image,app):
        print('Inconclusive. Check the matching CMakeCache.txt.')
        return
    print('Both public templates present. Likely player configuration: katamari.toml')
    selected=sd/'katamari.toml'
    alt=sd/'renut.toml'
    if not selected.is_file():
        print('No local katamari.toml provided')
        return
    if alt.is_file():
        print('Identical player files:', selected.read_bytes()==alt.read_bytes())
    flags=settings(app/'katamari_switch_defaults.toml')
    flags.update(settings(selected))
    for key in ('guest_network','net_offline_sockets'):
        print(key,flags.get(key,'no explicit override'))
    print('Static evidence only. No claim of runtime activity.')

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    for arg in ('image','app','sd'):
        parser.add_argument(arg,type=Path)
    report(**vars(parser.parse_args()))
