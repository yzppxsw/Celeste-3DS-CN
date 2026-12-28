#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p out
make -j4 JUMBO=1 ROMFS= EXTRA="-DPORT_BUILD=11 -DNO_TEST_SHORTCUTS" ICON=packaging/icon.png APP_TITLE=Celeste APP_DESCRIPTION="Celeste 3DS CN V3.3" APP_AUTHOR="yzppx"
python3 - <<'PY'
import wave
with wave.open("out/silence.wav", "wb") as f:
    f.setparams((2, 2, 32728, 0, "NONE", ""))
    f.writeframes(bytes(32728 * 3 * 4))
PY
bannertool makesmdh -s Celeste -l 'Celeste 3DS CN V3.3' -p 'yzppx' -i packaging/icon.png -o out/icon.icn
3dsxtool celeste3ds.elf out/celeste3ds.3dsx --smdh=out/icon.icn
bannertool makebanner -i packaging/banner.png -a out/silence.wav -o out/banner.bnr
makerom -f cia -o out/celeste3ds.cia -target t -elf celeste3ds.elf -rsf packaging/code.rsf -icon out/icon.icn -banner out/banner.bnr -ver 11
