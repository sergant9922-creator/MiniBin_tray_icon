#!/usr/bin/env bash
# Use a fresh Wine prefix so no existing installation or shortcuts are touched.
set -euo pipefail
setup=$(realpath "${1:?Pass the path to SetupW64.exe}")
test -f "$setup"
wine=${WINE:-wine}
sandbox=$(mktemp -d)
echo "Wine test files: $sandbox"
export HOME="$sandbox/home" WINEPREFIX="$sandbox/prefix" WINEARCH=win64
export WINEDLLOVERRIDES='winemenubuilder.exe=d;mscoree,mshtml='
mkdir "$HOME" "$WINEPREFIX"
"$wine" cmd /c ver
drive=$WINEPREFIX/drive_c
profile=$drive/users/$(id -un)
app=$profile/AppData/Local/Programs/MiniBin
start="$profile/AppData/Roaming/Microsoft/Windows/Start Menu/Programs/MiniBin.lnk"
desktop=$profile/Desktop/MiniBin.lnk
key='Software\Microsoft\Windows\CurrentVersion\Uninstall\MiniBin.Tray'

uninstall() {
    "$wine" "$app/Uninstall.exe" /S
    for _ in {1..30}; do
        if [[ ! -e $app/Uninstall.exe ]]; then break; fi
        sleep 0.5
    done
    [[ ! -e $app/MiniBin.exe && ! -e $app/Uninstall.exe && ! -e $desktop && ! -e $start ]]
    if "$wine" reg query "$1\\$key" >/dev/null 2>&1; then exit 1; fi
}

"$wine" "$setup" /S
"$wine" reg query "HKCU\\$key" /v DisplayVersion
[[ -f $start && ! -e $desktop ]]
"$wine" "$app/MiniBin.exe" --check
sed -i 's/^Transparency=.*/Transparency=30/' "$app/MiniBin.ini"
"$wine" "$setup" /S /Desktop
[[ -f $start && -f $desktop ]]
grep -q 'Transparency=30' "$app/MiniBin.ini"
"$wine" "$setup" /S /NoStartMenu
[[ ! -e $start && ! -e $desktop ]]
uninstall HKCU
test -f "$app/MiniBin.ini"

# NSIS consumes the remainder of the command line after /D= without quotes.
app="$drive/MiniBin Test"
"$wine" "$setup" /S /NoStartMenu '/D=C:\MiniBin' Test
"$wine" "$app/MiniBin.exe" --check
uninstall HKCU

app="$drive/Program Files/MiniBin"
start="$drive/ProgramData/Microsoft/Windows/Start Menu/Programs/MiniBin.lnk"
desktop="$drive/users/Public/Desktop/MiniBin.lnk"
"$wine" "$setup" /S /AllUsers /Desktop /NoStartMenu
"$wine" reg query "HKLM\\$key" /v DisplayVersion
[[ ! -e $start && -f $desktop && -f $app/MiniBin.defaults.ini && ! -e $app/MiniBin.ini ]]
"$wine" "$app/MiniBin.exe" --check
uninstall HKLM
test ! -e "$app/MiniBin.defaults.ini"
echo 'PASS: installation, shortcuts, upgrade and removal'
