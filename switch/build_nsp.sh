#!/usr/bin/env bash
set -euo pipefail

BASE="/e/Bo Sung/Alien shooter port"
REPOS="$BASE/repos"
NSP_WORK="$BASE/nsp_work"
OUT="$BASE/output"
KEYS="$BASE/prod.keys"
TITLE_ID="0100415331424f00"

export DEVKITPRO=/opt/devkitpro
export PATH="$DEVKITPRO/devkitA64/bin:$DEVKITPRO/tools/bin:$PATH"

if [ ! -f "$KEYS" ]; then
    echo "LOI: Khong tim thay file prod.keys tai: $KEYS"
    echo "Hay copy file E:\\prod.keys vao thu muc: E:\\Bo Sung\\Alien shooter port\\prod.keys roi chay lai!"
    exit 1
fi

echo "=== [1/4] Chuan bi hacBrewPack ==="
mkdir -p "$REPOS" "$NSP_WORK/exefs" "$NSP_WORK/control" "$OUT"
if [ ! -f "$REPOS/hacBrewPack/hacbrewpack.exe" ] && [ ! -f "$REPOS/hacBrewPack/hacbrewpack" ]; then
    if [ ! -d "$REPOS/hacBrewPack" ]; then
        git clone --depth 1 https://github.com/rlaphoenix/hacBrewPack.git "$REPOS/hacBrewPack"
    fi
    if [ ! -f "$REPOS/hacBrewPack/config.mk" ]; then
        cp "$REPOS/hacBrewPack/config.mk.template" "$REPOS/hacBrewPack/config.mk"
    fi
    if ! command -v gcc >/dev/null 2>&1; then
        pacman -Sy --noconfirm --needed gcc
    fi
    make -C "$REPOS/hacBrewPack"
fi
HBP="$REPOS/hacBrewPack/hacbrewpack.exe"
[ -f "$HBP" ] || HBP="$REPOS/hacBrewPack/hacbrewpack"

echo "=== [2/4] Cap nhat exefs/main, main.npdm va control.nacp ==="
elf2nso "$BASE/build-opengromada-switch/AlienShooter.elf" "$NSP_WORK/exefs/main"
npdmtool "$BASE/application.npdm.json" "$NSP_WORK/exefs/main.npdm"
nacptool --create "Alien Shooter" "Port boi Bonano" "1.0.0" "$NSP_WORK/control/control.nacp" --titleid="$TITLE_ID"

echo "=== [3/4] Kiem tra icon 256x256 ==="
if [ ! -f "$NSP_WORK/control/icon_AmericanEnglish.dat" ]; then
    ICON_SRC="$BASE/SD_CARD/switch/alienshooter/data/splash.png"
    [ -f "$ICON_SRC" ] || ICON_SRC="$BASE/SD_CARD/switch/alienshooter/data/splash.jpg"
    [ -f "$ICON_SRC" ] || ICON_SRC="$BASE/build-opengromada-switch/icon.jpg"
    python3 - "$ICON_SRC" "$NSP_WORK/control/icon_AmericanEnglish.dat" << 'PYEOF'
import sys
from PIL import Image
src, dst = sys.argv[1], sys.argv[2]
im = Image.open(src).convert("RGB")
w, h = im.size
if w > h:
    im = im.crop((w - h, 0, w, h))
im = im.resize((256, 256), Image.LANCZOS)
im.save(dst, "JPEG", quality=92, progressive=False, optimize=False)
PYEOF
fi
ls -lh "$NSP_WORK/control/icon_AmericanEnglish.dat"

echo "=== [4/4] Dong goi AlienShooter_Bonano.nsp ==="
rm -rf "$NSP_WORK/hacbrewpack_nca" "$NSP_WORK/hacbrewpack_temp" "$NSP_WORK/hacbrewpack_nsp"
mkdir -p "$NSP_WORK/hacbrewpack_nca" "$NSP_WORK/hacbrewpack_temp" "$NSP_WORK/hacbrewpack_nsp"

CLEAN_KEYS="$NSP_WORK/hacbrewpack.keys"
[ -f "$CLEAN_KEYS" ] || CLEAN_KEYS="$KEYS"

"$HBP" \
    -k "$CLEAN_KEYS" \
    --nologo \
    --noromfs \
    --exefsdir "$NSP_WORK/exefs" \
    --controldir "$NSP_WORK/control" \
    --ncadir "$NSP_WORK/hacbrewpack_nca" \
    --tempdir "$NSP_WORK/hacbrewpack_temp" \
    --nspdir "$NSP_WORK/hacbrewpack_nsp"

BUILT_NSP=$(ls "$NSP_WORK/hacbrewpack_nsp"/*.nsp | head -n 1)
cp -f "$BUILT_NSP" "$OUT/AlienShooter_Bonano.nsp"
echo "=== HOAN TAT! File NSP da luu tai: $OUT/AlienShooter_Bonano.nsp ==="
ls -lh "$OUT/AlienShooter_Bonano.nsp"
