"""Build the phone package from the independently compiled Switch application."""
from pathlib import Path
import sys,zipfile
nro=Path(sys.argv[1]).read_bytes()
if nro[16:20]!=b'NRO0' or not 0x80<=int.from_bytes(nro[24:28],'little')<=len(nro):
    raise ValueError('invalid application')
with zipfile.ZipFile(sys.argv[2],'x',compression=zipfile.ZIP_DEFLATED) as z:
    z.write(Path(__file__).with_name('sessoes.py'),'__main__.py')
    z.writestr('ReXGlue-Sessions.nro',nro)
