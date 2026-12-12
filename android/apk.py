"""apk.py base.apk out.apk classes.dex libdir [--external-game]: the APK aapt2 made (manifest), plus classes.dex and every
libdir/<abi>/*.so as lib/<abi>/*.so, stored uncompressed (android:extractNativeLibs="false": Android maps them
straight from the APK, which zipalign -P 16 then aligns). --external-game omits libmhgugame.so. android/apk.mk."""
import os
import sys
import zipfile

if len(sys.argv) not in (5, 6) or (len(sys.argv) == 6 and sys.argv[5] != '--external-game'):
    raise SystemExit(__doc__)
base, out, dex, libdir = sys.argv[1:5]
external_game = len(sys.argv) == 6
with zipfile.ZipFile(base) as src, zipfile.ZipFile(out, 'w') as dst:
    for item in src.infolist():
        dst.writestr(item, src.read(item.filename))
    dst.write(dex, 'classes.dex', compress_type=zipfile.ZIP_DEFLATED)
    for abi in sorted(os.listdir(libdir)):
        for name in sorted(os.listdir(os.path.join(libdir, abi))):
            if name.endswith('.so') and not (external_game and name == 'libmhgugame.so'):
                dst.write(os.path.join(libdir, abi, name), f'lib/{abi}/{name}', compress_type=zipfile.ZIP_STORED)
