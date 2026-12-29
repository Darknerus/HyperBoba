Hyper Boba 1.3 — color-picker hotfix

Changes:
- Prevents viewport selection/dragging while coordinate or color dialogs are open.
- Color updates live while dragging in the HSV palette and value bar.

Shadows are not upgraded in this hotfix. The next lighting update should integrate the official raylib shadow-mapping example as a multi-pass renderer with shader files; the old fake contact-shadow circles are not presented as real shadows.

Build using the included GitHub Actions workflow.
