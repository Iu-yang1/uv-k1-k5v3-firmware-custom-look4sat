"""Validate and bundle standard L4S with the separately installed SatBand app."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import zipfile
import zlib


def validate_firmware(blob):
    if len(blob) < 56:
        raise ValueError("Missing full L4S firmware package")
    magic, ni, na, crc = struct.unpack('<4sIII', blob[-16:])
    if magic != b'FWAT' or ni + na + 16 != len(blob) or not 8 <= ni <= 120320:
        raise ValueError("Invalid FWAT layout or insufficient firmware reserve")
    if zlib.crc32(blob[:-16]) != crc or not 32 <= na <= 24576:
        raise ValueError("Invalid package checksum or asset capacity")
    sp, reset = struct.unpack('<II', blob[:8])
    # The descending stack starts at _estack = ORIGIN(RAM) + LENGTH(RAM).
    if sp != 0x20004000 or not reset & 1 or not 0x08002800 <= reset-1 < 0x08002800+ni:
        raise ValueError("Invalid firmware vectors")
    asset = blob[ni:-16]
    am, av, ah, size, ac = struct.unpack('<4sHHII', asset[:16])
    if (am, av, ah) != (b'FWA1', 1, 32) or size + 32 != na or zlib.crc32(asset[32:]) != ac:
        raise ValueError("Invalid external asset pack")
    return dict(image_bytes=ni, image_free_bytes=120832-ni, asset_bytes=na)


def validate_app(blob):
    if len(blob) < 66:
        raise ValueError("Missing SatBand executable")
    h = struct.unpack('<4sHBBIIHH16s16sIIHH', blob[:64])
    if h[:4] != (b'FAP1', 1, 1, 2) or not 2 <= h[4] <= 4096 or h[4]+64 != len(blob):
        raise ValueError("SatBand must fit the standard L4S level-2 ABI")
    if h[5] != zlib.crc32(blob[64:]) or h[6] & 1 or h[6]+2 > h[4]:
        raise ValueError("Invalid SatBand CRC or entry")
    if h[8].rstrip(b'\0') != b'SatBand' or h[10:] != (0x20000280, 0, 0, 0):
        raise ValueError("Wrong app, workspace or unsupported assets/capabilities")
    if h[7] & 0xF00 != 0x500 or h[7] & 5 != 5:
        raise ValueError("Missing SatBand shortcut/commit/return-to-main flags")
    return dict(code_bytes=h[4], shortcut='F + 5', selector='F + 7, SatBand, MENU')


INSTALL = '''L4S + SatBand / UV-K1 and UV-K5 V3 PY32F071 only

Back up calibration, settings and app slots before installation.
1. Use https://iu-yang1.github.io/uv-k1-k5v3-firmware-custom-look4sat/
   (L4S edition), not upstream UV Studio, to install L4S.bin.
   This full FWAT package includes matching external resources. Do not raw-flash
   the combined BIN to internal flash and do not use the image-only BIN.
2. Restart the radio into standard L4S. In UV Studio open Apps, refresh the
   inventory, choose an empty slot, and install SatBand.app. Verify readback.
   Do not erase another app or flash a full external-memory dump.
3. From the normal VFO screen, press F then short 5 to launch SatBand directly.
   Alternatively F then 7 opens Apps: select SatBand with UP/DOWN, then MENU.
   If F + 5 double-beeps, check that SatBand was installed and refresh the slot list.
4. EXIT returns to the normal radio screen. Leave L4S satellite control before
   opening an independent app. Never install apps or change firmware during TX.
The app is included in this ZIP, not embedded into L4S.bin. Both steps are required.
No physical radio or RF validation is implied by this software candidate.

仅适用于 UV-K1 / UV-K5 V3 PY32F071，不适用于初代 UV-K5。
先备份校准、配置与应用。使用上方网址的 L4S edition 安装完整 L4S.bin，
重启到标准 L4S 后，在应用管理刷新列表，选择空槽安装 SatBand.app 并回读核对。
本包不是自动合并刷写文件，刷固件和安装应用需要分别执行。
回到普通 VFO 界面，按 F 再短按 5 进入频谱。
也可以 F + 7 打开应用列表，上下选择 SatBand，MENU 进入，EXIT 返回。
F + 5 双响表示无法启动，请核对安装。长按 5 原有功能保留。
卫星控制期间请先退出控制，再启动独立应用。发射期间不要安装或刷写。
'''


def build_bundle(build, out, source_commit, uncommitted=False):
    fw = (build / 'L4S/look4sat.f4hwn630.bin').read_bytes()
    app = (build / 'Apps/SatBand.app').read_bytes()
    report = dict(source_commit=source_commit, uncommitted=uncommitted,
                  firmware=validate_firmware(fw), satband=validate_app(app),
                  hardware_verified=False, rf_verified=False)
    files = {'L4S.bin': fw, 'SatBand.app': app, 'INSTALL.txt': INSTALL.encode('utf-8')}
    report['sha256'] = {name: hashlib.sha256(data).hexdigest() for name, data in files.items()}
    files['verification.json'] = (json.dumps(report, indent=2)+'\n').encode()
    files['SHA256SUMS.txt'] = ''.join(
        f'{hashlib.sha256(data).hexdigest()}  {name}\n' for name, data in files.items()).encode()
    out.mkdir(parents=True, exist_ok=True)
    target = out / 'L4S-SatBand.zip'
    with zipfile.ZipFile(target, 'w', zipfile.ZIP_DEFLATED) as z:
        for name, data in files.items():
            z.writestr(name, data)
    with zipfile.ZipFile(target) as z:
        if z.testzip() or any(z.read(name) != data for name, data in files.items()):
            raise ValueError("Release bundle readback failed")
    return target


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--build', type=Path, default=Path('build'))
    p.add_argument('--out', type=Path, default=Path('build/L4S-release'))
    p.add_argument('--source-commit', required=True)
    p.add_argument('--uncommitted', action='store_true')
    args = p.parse_args()
    print(build_bundle(args.build, args.out, args.source_commit, args.uncommitted))
