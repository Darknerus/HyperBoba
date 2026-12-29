# Hyber Boba 1.0 alpha

A C++20 3D-editor prototype built with raylib.

## Features in this alpha
- 3D viewport with orbit camera, zoom and pan
- Cube, sphere and cylinder primitives
- Mouse selection and axis-constrained movement (hold X, Y or Z while dragging)
- Duplicate selected object with Ctrl+D
- Object list, transform panel, camera panel
- Directional sun and point-light scene objects (sun direction is independent from its position)
- Theme accent customization
- `.hb` scene save/load
- Render screenshot to PNG
- Asset path field for importing OBJ/GLTF/GLB models

## Build
Install CMake 3.20+ and a C++20 compiler. CMake downloads raylib automatically.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Run:
- Windows: `build/Release/HyberBoba.exe` (or `build/HyberBoba.exe`)
- Linux/macOS: `./build/HyberBoba`

## Controls
- Left click: select object
- Left drag: move selected object in the ground plane
- Hold X / Y / Z while dragging: constrain movement to that axis
- Middle drag: pan camera
- Right drag: orbit camera
- Mouse wheel: zoom
- Ctrl+D: duplicate
- Delete: delete selected object
- F: frame selected object
- Ctrl+S: save scene
- Ctrl+O: load scene
- F12: save viewport screenshot

## Notes
This is an alpha foundation, not a finished Blender replacement. The current renderer uses raylib's real-time 3D pipeline. The editor UI is intentionally self-contained and avoids extra UI dependencies. Advanced shadow mapping, a full asset-store backend, and polished material editing are planned for later alpha iterations.
