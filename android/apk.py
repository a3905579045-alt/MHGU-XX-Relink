"""apk.py base.apk out.apk classes.dex libdir [--external-game]: the APK aapt2 made (manifest), plus classes.dex and every
libdir/<abi>/*.so as lib/<abi>/*.so, stored uncompressed (android:extractNativeLibs="false": Android maps them
straight from the APK, which zipalign -P 16 then aligns). --external-game includes only the host libraries."""
import os
import sys
import zipfile

if len(sys.argv) not in (5, 6) or (len(sys.argv) == 6 and sys.argv[5] != '--external-game'):
    raise SystemExit(__doc__)
base, out, dex, libdir = sys.argv[1:5]
external_game = len(sys.argv) == 6
with zipfile.ZipFile(base) as src:
    if external_game:
        for name in ('assets/licenses/LICENSE.txt', 'assets/licenses/THIRD_PARTY_NOTICES.txt'):
            if name not in src.namelist() or not src.read(name).strip():
                raise SystemExit(f'apk: missing or empty {name}')
        if any(n.startswith(('lib/', 'assets/bonus/')) for n in src.namelist()):
            raise SystemExit('apk: unexpected library or bonus save in base APK')
    with zipfile.ZipFile(out, 'w') as dst:
        for item in src.infolist():
            dst.writestr(item, src.read(item))
        dst.write(dex, 'classes.dex', compress_type=zipfile.ZIP_DEFLATED)
        for abi in sorted(os.listdir(libdir)):
            names = ('libSDL3.so', 'libmain.so') if external_game else sorted(os.listdir(os.path.join(libdir, abi)))
            for name in names:
                if name.endswith('.so'):
                    dst.write(os.path.join(libdir, abi, name), f'lib/{abi}/{name}', compress_type=zipfile.ZIP_STORED)
