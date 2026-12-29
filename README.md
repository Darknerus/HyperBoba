# Hyper Boba 1.4 alpha — Shadowmap & Color Fix

This update replaces the fake layered-cylinder contact shadows with directional shadow mapping based on the official raylib shadowmap rendering example. The depth map is rendered from the sun direction each frame; the scene shader samples it with 3x3 PCF filtering. The shadow shader is embedded in `src/main.cpp`, so no external shader files are required at runtime.

Also stabilizes the color palette target: the selected object is captured when the palette opens, and live HSV changes are applied to that object while dragging in the palette.

## Build

Use the included GitHub Actions workflow (`Build Hyber Boba for Windows`) or build with CMake and raylib 5.5.

## Notes

- Shadow mapping currently supports the main directional light (sun). Additional point lights are not shadow-casting yet.
- Shadow map resolution: 2048 × 2048.
- The source was structurally checked, but a Windows build and in-app visual test were not run in this environment.
- Shadow mapping approach adapted from the raylib example: https://github.com/raysan5/raylib/blob/master/examples/shaders/shaders_shadowmap_rendering.c
