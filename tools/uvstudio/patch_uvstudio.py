#!/usr/bin/env python3
"""Apply the L4S slot-capacity extension to a pinned upstream UV Studio checkout."""
import argparse
from pathlib import Path

DISCOVERY = """// INFO reports APP_ERR_SLOT only outside the firmware's physical slot range.
// The first invalid index is the count. Empty slots (APP_ERR_MAGIC) are valid
// addresses. The protocol is read-only; never infer capacity from a timeout.
async function appDiscoverSlotCount(probe = appInfo) {
  let lo = 1, hi = 100;
  const boundary = await probe(hi);
  if (boundary.status !== 1) throw new Error('Unsupported app slot boundary');
  while (lo < hi) {
    const mid = (lo + hi) >>> 1;
    const info = await probe(mid);
    if (info.status === 1) hi = mid;
    else if (info.status === 0 || info.status === 2) lo = mid + 1;
    else throw new Error('Unexpected app slot status: ' + info.status);
  }
  return lo;
}

"""

def replace_once(text, old, new):
    if text.count(old) != 1:
        raise ValueError("Upstream source changed: " + old[:100])
    return text.replace(old, new, 1)

def patch(root):
    path = root / "js" / "flash.js"
    source = path.read_text(encoding="utf-8")
    # L4S exposes the bounded app-slot service without Labs' raw flash service.
    # Keep each probed capability independent; never enable raw writes by name.
    source = replace_once(source, """  if (resolvedCapabilities && !firmwareUsesServiceNavigation(connectedFirmwareName)) {
    const labsFirmware = resolvedCapabilities.apps === true &&
      resolvedCapabilities.externalFlash === true;
    resolvedCapabilities = {
      ...resolvedCapabilities,
      apps: labsFirmware,
      externalFlash: labsFirmware
    };
  }
""", "")
    source = replace_once(source, "async function appErase(slot, ts, exact = false) {",
                          DISCOVERY + "async function appErase(slot, ts, exact = false) {")
    source = replace_once(source,
        "  return { slot, status: data[1], hdr: appParseHeader(data.subarray(2, 2 + APP_HDR_SIZE)) };",
        "  if (data.length !== 2 + APP_HDR_SIZE || data[0] !== slot) "
        "throw new Error('Mismatched app INFO response');\n"
        "  return { slot, status: data[1], hdr: appParseHeader(data.subarray(2, 2 + APP_HDR_SIZE)) };")
    source = replace_once(source,
        "    if (!firstInfo) return;                    // unsupported firmware -> modal shown",
        "    if (!firstInfo) return;                    // unsupported firmware -> modal shown\n"
        "    appSetSlotCount(await appDiscoverSlotCount());")
    # Do not allow a stale inventory to erase a slot after the device was swapped.
    source = replace_once(source, "    const ts = dev.timestamp;\n\n    log(t('appErasing', appSlotLabel(slot)), 'info');",
        "    if (await appDiscoverSlotCount() !== appActiveSlotCount) "
        "throw new Error('App capacity changed; refresh inventory before installing');\n"
        "    const ts = dev.timestamp;\n\n    log(t('appErasing', appSlotLabel(slot)), 'info');")
    source = replace_once(source,
        "    runningBuildId: fwPackage.toHex(data.subarray(36, 36 + fwPackage.BUILD_ID_SIZE))",
        "    capacity: (data.length >= 53 ? data[52] : 16) * 1024,\n"
        "    runningBuildId: fwPackage.toHex(data.subarray(36, 36 + fwPackage.BUILD_ID_SIZE))")
    source = replace_once(source,
        "  log(t('fwAssetsWriting'), 'info');",
        "  if (pack.length > info.capacity) throw new Error('Firmware asset capacity exceeded; upgrade running firmware first');\n"
        "  log(t('fwAssetsWriting'), 'info');")
    source = replace_once(source,
        "    log(t('slotErasing', slot), 'info');\n    let st = await slotErase(slot, ts);",
        "    if (assets && assets.length > (await assetInfo(slot)).capacity) "
        "throw new Error('Firmware asset capacity exceeded; upgrade running firmware first');\n"
        "    log(t('slotErasing', slot), 'info');\n    let st = await slotErase(slot, ts);")
    path.write_text(source, encoding="utf-8")
    package = root / "js" / "firmware-package.js"
    package.write_text(replace_once(package.read_text(encoding="utf-8"),
        "const ZONE_SIZE = 0x4000;", "const ZONE_SIZE = 0x6000;"), encoding="utf-8")

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("uvstudio", type=Path)
    patch(parser.parse_args().uvstudio)
