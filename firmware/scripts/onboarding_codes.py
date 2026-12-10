#!/usr/bin/env python3
"""
Write the Matter onboarding codes of a build into a text file.

Called automatically by sysbuild.cmake after the factory data has been generated.
Reads factory_data.json and factory_data.txt (both created by the nRF Connect SDK when
CONFIG_CHIP_FACTORY_DATA_GENERATE_ONBOARDING_CODES=y) and writes a readable summary that
contains everything needed to create a QR code with any QR code generator.

Usage: onboarding_codes.py <factory_data_dir> <output_txt>
"""

import json
import sys
from pathlib import Path


def parse_codes(text: str) -> dict:
    """Parse 'Manualcode : ...' and 'QRCode : ...' lines."""
    codes = {}
    for line in text.splitlines():
        key, sep, value = line.partition(":")
        if sep:
            codes[key.strip().lower()] = value.strip()
    return codes


def main() -> int:
    if len(sys.argv) != 3:
        print(__doc__, file=sys.stderr)
        return 1

    factory_dir = Path(sys.argv[1])
    output = Path(sys.argv[2])

    data = json.loads((factory_dir / "factory_data.json").read_text())
    codes = parse_codes((factory_dir / "factory_data.txt").read_text())

    manual = codes.get("manualcode")
    qr = codes.get("qrcode")
    if not manual or not qr:
        print("onboarding_codes.py: codes missing in factory_data.txt", file=sys.stderr)
        return 1

    # Manual code in the usual 4-3-4 grouping, as printed on Matter labels.
    manual_grouped = f"{manual[0:4]}-{manual[4:7]}-{manual[7:]}" if len(manual) == 11 else manual

    output.write_text(
        "Matter onboarding codes\n"
        "=======================\n"
        "\n"
        f"Product          : {data.get('product_name', '')}\n"
        f"Vendor ID        : 0x{data['vendor_id']:04X}\n"
        f"Product ID       : 0x{data['product_id']:04X}\n"
        f"Discriminator    : {data['discriminator']} (0x{data['discriminator']:03X})\n"
        f"Setup passcode   : {data['passcode']:08d}\n"
        "\n"
        f"Manual code      : {manual}  ({manual_grouped})\n"
        f"QR code payload  : {qr}\n"
        "\n"
        "Create the QR code from the QR code payload exactly as shown, including the\n"
        "'MT:' prefix (any QR code generator, plain text, no URL).\n"
        "Preview with the Matter project's QR code helper:\n"
        f"https://project-chip.github.io/connectedhomeip/qrcode.html?data={qr}\n"
    )
    print(f"Onboarding codes written to {output}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
