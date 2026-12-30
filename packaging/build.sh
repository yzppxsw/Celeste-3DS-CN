#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p out
build=30
stable=1.8
make -j4 JUMBO=1 ROMFS= EXTRA="-DPORT_BUILD=$build -DPORT_STABLE=$stable -DNO_TEST_SHORTCUTS" ICON=packaging/icon.png APP_TITLE=Celeste APP_DESCRIPTION="Celeste 3DS CN stable $stable" APP_AUTHOR="yzppx"
python3 - <<'PY'
import wave
with wave.open("out/silence.wav", "wb") as f:
    f.setparams((2, 2, 32728, 0, "NONE", ""))
    f.writeframes(bytes(32728 * 3 * 4))
PY
bannertool makesmdh -s Celeste -l "Celeste 3DS CN stable $stable" -p 'yzppx' -i packaging/icon.png -o out/icon.icn
3dsxtool celeste3ds.elf out/celeste3ds.3dsx --smdh=out/icon.icn
bannertool makebanner -i packaging/banner.png -a out/silence.wav -o out/banner.bnr
"${MAKEROM:-makerom}" -f cia -o out/celeste3ds.cia -target t -elf celeste3ds.elf -rsf packaging/code.rsf -icon out/icon.icn -banner out/banner.bnr -ver "$build"
python3 - "$build" <<'PY'
import struct, sys
from pathlib import Path
data = Path("out/celeste3ds.cia").read_bytes()
header, _, _, cert, ticket = struct.unpack_from("<IHHII", data)
tik = sum((n + 63) & ~63 for n in (header, cert))
tmd = tik + ((ticket + 63) & ~63)
versions = [int.from_bytes(data[p:p+2], "big") for p in (tik + 0x1e6, tmd + 0x1dc)]
if versions != [int(sys.argv[1])] * 2 or data[tmd+0x18c:tmd+0x194].hex() != "000400000ce10500":
    sys.exit(f"Unexpected CIA ID or versions {versions}. Check makerom version handling before installing.")
PY
