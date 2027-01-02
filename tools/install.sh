#!/bin/bash
# Puts the last build into the Steam game, and keeps what belongs to it: without the .pdb and .map
# of exactly this build nobody can tell where a crash of it was.
#   tools/install.sh [--keep-only]    the second one leaves the Steam game alone
cd "$(dirname "$(readlink -f "$0")")/.." || exit 1
bin=msvc/bin/Release/Win32
steam="/c/Program Files (x86)/Steam/steamapps/common/Cry of Fear"
version=$(sed -n 's/^#define PRODUCTVER_STR "\([0-9.]*\).*/\1/p' MadSimonXI/resources/resource.h)
# Many builds have the same version, so the time of the build is part of the name. Crash reports have both.
stamp=$(python -c "import struct; d = open('$bin/CrashRpt.dll', 'rb').read(); print('%08X' % struct.unpack_from('<I', d, struct.unpack_from('<I', d, 60)[0] + 8))") || exit 1
version=$version-$stamp
keep=../builds/$version
mkdir -p "$keep"
cp -p $bin/CrashRpt.dll $bin/CrashRpt.pdb $bin/CrashRpt.map "$keep/" || exit 1
git rev-parse HEAD > "$keep/commit.txt"
git status --short -- MadSimonXI >> "$keep/commit.txt"
# About 50 MB each
ls -1dt ../builds/*/ | tail -n +31 | while read -r old; do rm -rf "$old"; done
echo "Kept $version in $(cygpath -w "$(readlink -f "$keep")")"
[ "$1" = --keep-only ] && exit 0

if powershell -NoProfile -Command "if (Get-Process cof -ErrorAction Ignore | Where-Object Path -like '*\\steamapps\\*') { exit 1 }"; then :; else
	echo "The game is running. Close it and try again."
	exit 1
fi
cmp -s $bin/CrashRpt.dll "$steam/cryoffear/cl_dlls/CrashRpt.dll" || cp -p "$steam/cryoffear/cl_dlls/CrashRpt.dll" ../CrashRpt.steam-previous.bak || exit 1
cp $bin/CrashRpt.dll "$steam/cryoffear/cl_dlls/CrashRpt.dll" && cmp $bin/CrashRpt.dll "$steam/cryoffear/cl_dlls/CrashRpt.dll" || exit 1
if ! cmp -s "$bin/Mad Simon XI Launcher.exe" "$steam/Mad Simon XI Launcher.exe"; then
	cp "$bin/Mad Simon XI Launcher.exe" "$steam/" && echo "The launcher, too"
fi
python - "$steam" <<'E' || exit 1
import filecmp, os, shutil, sys
for folder, _, files in os.walk('assets/cryoffear'):
    to = os.path.join(sys.argv[1], os.path.relpath(folder, 'assets'))
    os.makedirs(to, exist_ok=True)
    for name in files:
        a, b = os.path.join(folder, name), os.path.join(to, name)
        if not os.path.exists(b) or not filecmp.cmp(a, b, shallow=False):
            shutil.copyfile(a, b)
            print('  ' + os.path.relpath(b, sys.argv[1]))
E
echo "Installed $version"
