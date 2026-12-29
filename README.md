# Hyper Boba 1.4.1 alpha hotfix

Changes:
- Generate the shadow map before BeginDrawing(), matching raylib's official shadowmap example render-pass order.
- Pass per-object vertex tint through the custom shader so object colors are not discarded.

Build with the included GitHub Actions workflow. Runtime/Windows testing has not been performed in this environment.
