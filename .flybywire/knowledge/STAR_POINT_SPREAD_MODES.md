# Star Point-Spread Modes

## Distinction

A star's physical angular diameter is separate from the point-spread function used to display it. Most stars are unresolved point sources; FOV alone does not provide optical resolution.

## Current Runtime Choice

Fresh TheStars sessions use Legacy mode: an analytic normalized Gaussian with 0.5-pixel sigma. This keeps point sources sharp and fixed in screen space during preview zoom while conserving integrated flux. The generator supports multiplicative wheel zoom over 1–100°.

Angular mode remains available for consumers simulating an optical PSF with fixed angular width. Its CPU/GPU tangent-based formula and shader are unchanged.

## Session Compatibility

Session schema version 1 accepts 1–100° and restores saved render preferences. Existing Angular sessions are not migrated implicitly. Historical design documents remain historical; the completed `2026-12-25_Bug_StarZoomSoftness` session records the user-approved superseding behavior.
