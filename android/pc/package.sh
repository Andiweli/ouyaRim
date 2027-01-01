#!/bin/bash
# The Windows folder ouyaRim-Converter: package.sh outdir released-converter-dir version
# Its base is OpenSK-Vita's released Windows converter, as it is, without its Vita program and installer menu.
set -e
R=$(cd "$(dirname "$0")" && pwd); D=$1/ouyaRim-Converter; B=$2; V=$3
[ -n "$V" ] && [ -f "$B/bin/osk-mesh.exe" ] || { echo "package.sh outdir released-converter-dir version"; exit 1; }
rm -rf "$D"; mkdir -p "$D"/{scripts,ouya}
cp -r "$B"/{bin,lists,licenses,python} "$D/"
cp "$B/LICENSE" "$D/licenses/OpenSK-Vita.txt"
cp "$B"/scripts/{convert_all,opensk_install,pak_missing}.py "$D/scripts/"
cp "$R/converter.py" "$D/ouya/"
echo "$V, with the converters of OpenSK-Vita $(head -1 "$B/VERSION" | tr -d '\r')" > "$D/VERSION"
printf '%s\r\n' '@echo off' 'chcp 65001 >nul' 'title ouyaRim-Converter' 'cd /d "%~dp0"' \
  '"%~dp0python\python.exe" -X utf8 "%~dp0ouya\converter.py" %*' 'echo.' 'pause' > "$D/ouyaRim-Converter.bat"
sed 's/$/\r/' "$R/ReadMe-Converter.txt" > "$D/ReadMe.txt"
# everything the conversion starts or reads by name must be there
for f in $(grep -ohE '/scripts/[a-z_]+\.py' "$D"/scripts/convert_all.py | sort -u) \
  $(grep -oE 'self\.lists \+ "/[a-z_0-9]+\.txt' "$D/scripts/convert_all.py" | sed 's/.*"/\/lists/' | sort -u) \
  $(grep -oE 'self\.t\("osk-[a-z]+' "$D/scripts/convert_all.py" | sed 's/.*"\(.*\)/\/bin\/\1.exe/' | sort -u); do
  [ -f "$D$f" ] || { echo "missing: $f"; exit 1; }
done
(cd "$D" && find . -type f ! -name SHA256SUMS -print0 | LC_ALL=C sort -z | xargs -0 sha256sum > SHA256SUMS)
(cd "$1" && rm -f "ouyaRim-Converter-$V.zip" && zip -qrX "ouyaRim-Converter-$V.zip" ouyaRim-Converter)
ls -la "$1/ouyaRim-Converter-$V.zip"
