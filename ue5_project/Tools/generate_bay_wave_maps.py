"""Rebuild the six tiling slope fields sampled by Twilight Bay's M_SeaGlass.

Run with regular Python, NumPy and Pillow. This only writes PNG source files.
"""

import argparse
from pathlib import Path

import numpy as np
from PIL import Image


# Name, tile width (m), dominant wavelength (m), heading (degrees), spread exponent.
# Keep periods, wavelengths and headings in sync with M_SeaGlass.
BANDS = (
    ("Chop", 49.0, 2.86, 156, 5.5),
    ("Ripples", 14.3, 0.541, 193, 3.2),
    ("Catspaw", 4.73, 0.121, 165, 2.2),
)
RESOLUTION = 768
SLOPE_SCALE = 0.245


def generate_band(folder, rng, name, period, wavelength, heading, spread):
    frequency = np.fft.fftfreq(RESOLUTION) * RESOLUTION * 2 * np.pi / period
    kx, ky = np.meshgrid(frequency, frequency)
    k = np.maximum(np.hypot(kx, ky), 1e-6)
    peak = 2 * np.pi / wavelength
    angle = np.deg2rad(heading)
    alignment = (np.cos(angle) * kx + np.sin(angle) * ky) / k
    # One propagation cone keeps the quadrature fields out of phase in space.
    envelope = np.exp(-0.5 * (np.log(k / peak) / 0.43) ** 2)
    power = np.maximum(alignment, 0.0) ** spread * envelope / k**4
    spectrum = (rng.normal(size=k.shape) + 1j * rng.normal(size=k.shape)) * np.sqrt(power)
    dx = np.fft.ifft2(1j * spectrum * kx)
    dy = np.fft.ifft2(1j * spectrum * ky)
    amplitude = np.sqrt((np.mean(np.abs(dx) ** 2) + np.mean(np.abs(dy) ** 2)) / 2)
    for suffix, x, y in (("Cos", dx.real, dy.real), ("Sin", dx.imag, dy.imag)):
        slope = np.stack((x, y), axis=2) * (SLOPE_SCALE / amplitude)
        z = np.sqrt(np.maximum(0.0, 1.0 - np.sum(slope * slope, axis=2, keepdims=True)))
        normals = np.concatenate((slope, z), axis=2)
        data = np.clip((normals + 1.0) * 127.5 + 0.5, 0, 255).astype("uint8")
        Image.fromarray(data).save(folder / f"T_{name}{suffix}.png")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="Folder for the six PNG files")
    args = parser.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    rng = np.random.default_rng(146832)
    for band in BANDS:
        generate_band(args.output, rng, *band)


if __name__ == "__main__":
    main()
