"""Read-only inspection of the Switch port's public configuration. Python 3.11+.
Run with a source root and optionally --cache CMakeCache.txt --sd path/to/fifa16-nx.
No network access, code execution, game images, credentials or configuration edits.
"""
from pathlib import Path
import argparse
import re
import tomllib

def settings(path):
    with path.open('rb') as stream:
        data = tomllib.load(stream)
    result = {}
    for key in ('guest_network', 'net_offline_sockets'):
        if key in data:
            if type(data[key]) is not bool:
                raise ValueError(f'{path.name}: invalid {key} type')
            result[key] = data[key]
    return result

def inspect(root, cache=None, sd=None):
    app = root/'app'
    dist = root/'dist/switch/fifa16-nx'
    sources = [app/'katamari_switch_defaults.toml', app/'katamari_switch.toml',
               *(dist/name for name in ('renut.toml','renut_ab.toml','renut_play.toml'))]
    for path in sources:
        print(path.name, settings(path) or 'no explicit network flags')
    for name, path in [('guest_network','kernel/xam/xam_net.cpp'),('net_offline_sockets','system/xsocket.cpp')]:
        src=(root/'sdk/src'/path).read_text()
        match=re.search(r'REXCVAR_DEFINE_BOOL\(\s*'+name+r'\s*,\s*(true|false)\s*,',src)
        print(name,'SDK default',match[1] if match else 'unknown')
    if not cache:
        print('Active config unknown without the matching build cache')
        return
    match=re.search(r'^KATAMARI_BUILTIN_CONFIG:BOOL=(ON|OFF|TRUE|FALSE|1|0)$',cache.read_text(),re.M)
    if not match:
        raise ValueError('Missing or unsupported KATAMARI_BUILTIN_CONFIG setting')
    name='katamari.toml' if match[1] in ('ON','TRUE','1') else 'renut.toml'
    print('Expected player file',name)
    if sd:
        path=sd/name
        print('SD flags',settings(path) if path.is_file() else 'file missing')
    print('Static evidence only. Effective values and service calls require runtime evidence.')

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root',type=Path)
    parser.add_argument('--sd',type=Path)
    parser.add_argument('--cache',type=Path)
    args=parser.parse_args()
    inspect(args.root,args.cache,args.sd)
