"""Validate ESP8266 raw .bin headers and eboot size/CRC fields offline."""
import argparse
import binascii
import hashlib
import struct
from pathlib import Path


def verify(image, max_bytes=None):
    if max_bytes is not None and len(image) > max_bytes:
        raise ValueError(f"image is {len(image)} bytes, budget is {max_bytes}")
    if len(image) < 4120 or image[0] != 0xE9 or image[4096] != 0xE9:
        raise ValueError("expected a raw ESP8266 OTA image")
    if struct.unpack_from("<I", image, 4)[0] >> 16 != 0x4010:
        raise ValueError("unexpected ESP8266 boot entry address")
    size, expected_crc = struct.unpack_from("<II", image, 4112)
    if size != len(image):
        raise ValueError(f"eboot image size says {size}, file is {len(image)}")
    with_zeros = image[:4112] + bytes(8) + image[4120:]
    # The ESP8266 uses a non-reflected, non-final-XOR CRC; crc32() in
    # Python is reflected with a final XOR. Reverse each byte and the result.
    reflected = bytes(int(f"{i:08b}"[::-1], 2) for i in range(256))
    crc = binascii.crc32(with_zeros.translate(reflected)) ^ 0xFFFFFFFF
    actual_crc = int(f"{crc:032b}"[::-1], 2)
    if actual_crc != expected_crc:
        raise ValueError("eboot image CRC mismatch")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("--max-bytes", type=int)
    args = parser.parse_args()
    data = args.image.read_bytes()
    try:
        verify(data, args.max_bytes)
    except ValueError as error:
        parser.exit(1, f"{args.image}: {error}\n")
    print(f"{args.image}: ESP8266 headers and CRC OK, {len(data)} bytes")
    print(f"SHA-256: {hashlib.sha256(data).hexdigest()}")
