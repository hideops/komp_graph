# Lab 2 — Vulkan texture mapping

This project builds on the previous Vulkan starter lab. The application loads texture maps from `textures/` at runtime. The materials shown in ImGui are:

- Stone: albedo + low-intensity specular + black emissive
- Neon: albedo + black specular + emissive grid
- Metal: albedo + striped specular + black emissive
- Magma: albedo + specular + emissive orange texture

Each scene object has its own material selector, tint, and advanced animated-sampling toggle. The advanced object samples the albedo at several animated UV coordinates and blends the samples with time-dependent color modulation. The sampling controls are sent through fragment push constants.

The mesh uses position, face normal, and UV attributes. Vertex and index data are uploaded using mapped staging buffers and copied into GPU-only buffers. A single dynamic uniform buffer stores both objects, with aligned dynamic offsets passed when descriptor sets are bound. Every material owns a descriptor set containing that dynamic UBO and albedo/specular/emissive image-sampler triplet. Missing specular/emissive maps are represented by the black fallback texture.

## Build

Requirements: Vulkan SDK, CMake 3.20+, and a C++20 compiler. GLFW, vk-bootstrap, VMA, GLM, ImGui, and stb_image are fetched by CMake.

Configure and build from the project directory:


```sh
cmake --preset debug
cmake --build build-debug
```

Run the executable with the project root as the working directory so shader and texture paths resolve.
