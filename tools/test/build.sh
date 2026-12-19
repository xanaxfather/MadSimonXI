#!/bin/bash
# Builds Release, about 30 seconds. Prints only errors, warnings and the result.
sln=$(cygpath -w "$(dirname "$(readlink -f "$0")")/../../msvc/Cry of Fear.sln")
vs="/c/Program Files (x86)/Microsoft Visual Studio/Installer/vswhere.exe"
msbuild=$("$vs" -latest -products '*' -requires Microsoft.Component.MSBuild -find 'MSBuild\**\Bin\MSBuild.exe' | head -1 | tr -d '\r')
MSYS_NO_PATHCONV=1 "$(cygpath "$msbuild")" "$sln" /m /nologo /v:m /p:Configuration=Release /p:Platform=x86 \
	/p:PlatformToolset=v145 /p:WindowsTargetPlatformVersion=10.0.26100.0 2>&1 | grep -E "error|warning|\.dll" | sort -u | head -40 | cut -c1-260
