# Third party notices

## Cloud Lab

The River Valley sky includes the cellular noise tile from
[Cloud Lab by Lovis Odin](https://github.com/lovisdotio/cloud-lab/tree/ca81df11147cdfc32b9a65cac83fc8c7dc6e5ba3).
`Runtime/Resources/GrassEngine/CloudCells.bytes` is the unmodified `engine/cells.dat`.
`ValleyCloudForm.cs` adapts the generator and parameters from `forms.mjs` and
`library.mjs`. The cloud shaders adapt `volume.glsl`, `bake.glsl` and `trace.glsl`
to Unity's compute and URP sky passes.

```text
MIT License

Copyright (c) 2026 Lovis Odin

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

## Highland terrain

The JPEGs in `Runtime/Resources/GrassEngine/Fells` are unmodified 1K material
maps from [Poly Haven](https://polyhaven.com/license), released under
[CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/).

| Unity resource | Material | Maps |
| --- | --- | --- |
| Turf | [Grass Ground](https://polyhaven.com/a/grass_ground) | Diffuse and DirectX normal |
| Shingle | [Rock Ground 02](https://polyhaven.com/a/rock_ground_02) | Diffuse and DirectX normal |
| Crag | [Aerial Rocks 02](https://polyhaven.com/a/aerial_rocks_02) | Diffuse and DirectX normal |
| Schist | [Rock Face 04](https://polyhaven.com/a/rock_face_04) | Diffuse |
| Moor | [Aerial Grass Rock](https://polyhaven.com/a/aerial_grass_rock) | Diffuse |
