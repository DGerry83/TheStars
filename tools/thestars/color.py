"""Standard-library stellar color, temperature, spectral, and direction helpers.

Formulas follow the legacy Cinematic Shaders converter (Tanner Helland blackbody
RGB in [0, 1], Ballesteros B-V temperature clamped to [1000, 40000] K with default
5778 K, and O/B/A/F/G/K/M/L -> 0..7 with Unknown = 255). Blackbody output is
returned directly without an extra gamma curve for legacy STRC compatibility.
"""

from __future__ import annotations

import math

from .catalog_format import SpectralType

DEFAULT_TEMPERATURE_K = 5778.0
MIN_TEMPERATURE_K = 1000.0
MAX_TEMPERATURE_K = 40000.0
MIN_COLOR_INDEX = -0.5
MAX_COLOR_INDEX = 3.0
POSITION_EPSILON = 0.0001

SPECTRAL_LETTER_MAP = {
    "O": SpectralType.O,
    "B": SpectralType.B,
    "A": SpectralType.A,
    "F": SpectralType.F,
    "G": SpectralType.G,
    "K": SpectralType.K,
    "M": SpectralType.M,
    "L": SpectralType.L,
}


def _require_finite_scalar(value: float, name: str) -> float:
    if isinstance(value, bool) or not isinstance(value, (int, float)) or not math.isfinite(value):
        raise ValueError(f"{name} must be a finite number")
    return float(value)


def blackbody_rgb(temperature: float) -> tuple[float, float, float]:
    """Return Tanner Helland RGB components in [0, 1] for a Kelvin temperature."""
    t = _require_finite_scalar(temperature, "temperature")
    t = max(MIN_TEMPERATURE_K, min(MAX_TEMPERATURE_K, t))
    tmp = t / 100.0

    if tmp <= 66.0:
        r = 255.0
    else:
        r = 329.698727446 * pow(tmp - 60.0, -0.1332047592)
        r = max(0.0, min(255.0, r))

    if tmp <= 66.0:
        g = 99.4708025861 * math.log(tmp) - 161.1195681661
        g = max(0.0, min(255.0, g))
    else:
        g = 288.1221695283 * pow(tmp - 60.0, -0.0755148492)
        g = max(0.0, min(255.0, g))

    if tmp >= 66.0:
        b = 255.0
    elif tmp <= 19.0:
        b = 0.0
    else:
        b = 138.5177312231 * math.log(tmp - 10.0) - 305.0447927307
        b = max(0.0, min(255.0, b))

    return (r / 255.0, g / 255.0, b / 255.0)


def color_index_to_temp(ci: str | float | None) -> float:
    """Convert B-V color index to Kelvin; default to 5778 K for missing/invalid input."""
    if ci is None or isinstance(ci, bool):
        return DEFAULT_TEMPERATURE_K
    if isinstance(ci, str) and ci.strip() == "":
        return DEFAULT_TEMPERATURE_K
    try:
        bv = float(ci)
    except (TypeError, ValueError):
        return DEFAULT_TEMPERATURE_K
    if not math.isfinite(bv):
        return DEFAULT_TEMPERATURE_K

    bv = max(MIN_COLOR_INDEX, min(MAX_COLOR_INDEX, bv))
    t = 4600.0 * (1.0 / (0.92 * bv + 1.7) + 1.0 / (0.92 * bv + 0.62))
    return max(MIN_TEMPERATURE_K, min(MAX_TEMPERATURE_K, t))


def spectral_type_to_enum(spectral: str | None) -> SpectralType:
    """Map the leading spectral letter to C07 SpectralType (Unknown for unmapped)."""
    if not isinstance(spectral, str):
        return SpectralType.Unknown
    s = spectral.strip()
    if not s:
        return SpectralType.Unknown
    return SPECTRAL_LETTER_MAP.get(s[0].upper(), SpectralType.Unknown)


def normalize_direction(x: float, y: float, z: float) -> tuple[float, float, float]:
    """Normalize a finite 3D vector; tiny lengths below 1e-4 fall back to (0, 0, 1)."""
    x_val = _require_finite_scalar(x, "x")
    y_val = _require_finite_scalar(y, "y")
    z_val = _require_finite_scalar(z, "z")
    length = math.sqrt(x_val * x_val + y_val * y_val + z_val * z_val)
    if length < POSITION_EPSILON:
        return (0.0, 0.0, 1.0)
    return (x_val / length, y_val / length, z_val / length)
