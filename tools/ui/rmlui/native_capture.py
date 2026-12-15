"""Validate native framebuffer dimensions before using captures as evidence."""
import argparse
import json
from pathlib import Path


def parse_size(value):
    try:
        width, height = map(int, value.lower().split('x'))
        if not (320 <= width <= 7680 and 240 <= height <= 4320):
            raise ValueError
    except (ValueError, AttributeError):
        raise argparse.ArgumentTypeError('size must be WIDTHxHEIGHT, from 320x240 to 7680x4320') from None
    return width, height


def read_rgba(path, expected_size):
    path = Path(path)
    metadata = json.loads(Path(str(path)+'.json').read_text(encoding='utf-8'))
    actual = metadata['width'], metadata['height']
    client = metadata['client_width'], metadata['client_height']
    if any(type(value) is not int or value <= 0 for value in actual+client):
        raise ValueError(f'Invalid framebuffer/client dimensions: {path}')
    if actual != tuple(expected_size) or client != actual:
        raise ValueError(f'Framebuffer/client size mismatch: requested {expected_size}, actual {actual}, client {client}: {path}')
    pixels = path.read_bytes()
    if len(pixels) != actual[0]*actual[1]*4:
        raise ValueError(f'Truncated or oversized RGBA capture: {path}')
    return pixels
