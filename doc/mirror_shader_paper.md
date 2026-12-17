# Real-Time Mirror Rendering in the OpenGL Rasterizer

## Abstract

This project implements real-time mirror surfaces for spheres in an OpenGL 4.1 rasterizer. The effect uses environment mapping rather than ray tracing. A cubemap stores images of the surrounding scene along six directions. At each mirror fragment, the shader reflects the view direction around the surface normal and samples the cubemap at that reflected direction. A dynamic capture pass also renders the scene into each mirror's cubemap, allowing nearby objects and other mirrors to appear in reflections.

## Scene Setup

[creative_scene.json](../OpenGL/creative_scene.json) defines a material named `mirror` with type `Mirror`. Three spheres use this material. In [rasterizer.cpp](../OpenGL/rasterizer.cpp), `RasterSceneLoader::addShader` converts this type into a mirror flag of `1.0`. During shape creation, the loader marks every sphere using that material as a mirror sphere and records the sphere's world-space center. The material does not use diffuse or Blinn-Phong lighting.

Each vertex also carries position, normal, diffuse/specular colors, shininess, texture coordinates, and the mirror flag. The CPU uploads these values to the VAO and VBO. The mirror flag is interpolated across triangles and tested in the fragment shader.

## Environment and Dynamic Cubemaps

A cubemap contains positive and negative X, Y, and Z textures. The renderer loads a 3-by-4 vertical-cross PNG when supplied, or creates a studio-style environment as a fallback. This static cubemap provides the background reflection for every mirror.

More importantly, `captureSceneReflections` in [rasterizer.cpp](../OpenGL/rasterizer.cpp) creates a separate 256-by-256 framebuffer and cubemap for each mirror sphere. It captures each direction with a 90-degree field of view. The virtual camera is placed at the mirror's center and points along positive X, negative X, positive Y, negative Y, positive Z, and negative Z. The renderer excludes the mirror currently being captured, renders the surrounding scene into all six faces, and stores the result in the mirror's cubemap.

Three capture iterations improve reflections between multiple mirrors. When another mirror is drawn during capture, the program uses its previously generated cubemap. This produces multiple-mirror effects without recursively tracing rays.

## Fragment Shader Calculation

The mirror calculation is in [rasterizer.frag](../OpenGL/rasterizer.frag). The shader first computes the normalized surface normal and the direction from the fragment position `P` toward the camera `C`:

\[
\mathbf{N}=\operatorname{normalize}(\mathbf{worldNormal}),
\qquad
\mathbf{V}=\operatorname{normalize}(C-P)
\]

It then reflects the incoming ray using GLSL's `reflect` function:

\[
\mathbf{R}=\operatorname{reflect}(-\mathbf{V},\mathbf{N})
\]

The negative view direction points toward the surface, while `R` points away from it after reflection. The shader samples the cubemap with:

```glsl
fragmentColor = vec4(texture(environmentMap, R).rgb, 1.0);
```

A mirror fragment therefore bypasses texture-based diffuse lighting and Blinn-Phong lighting. The cubemap face nearest to `R` supplies the reflected color.

## Rendering Integration and Limitations

Before the main render loop, the program creates the static environment, dynamic reflection maps, and the scene's GPU resources. During each frame, it binds the appropriate cubemap for every mirror draw range and draws that range with the mirror branch. Camera movement changes `cameraPosition`, so the reflected direction changes as the user moves around the scene.

This produces a smooth, inexpensive mirror approximation. It is not a ray tracer: it does not handle refraction, roughness, exact recursive bounces, or ray-sphere intersections. It is also limited to the resolution and quality of each 256-by-256 cubemap. The result is practical for real-time OpenGL because it provides accurate-looking surroundings and convincing reflections between spheres while remaining much cheaper than full ray tracing.
