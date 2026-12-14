# soundlator

## Compile (Windows)

```bat
setup.bat
```

## Deps (`third_party/`)

| lib | version | use |
|---|---|---|
| OpenAL Soft | precompiled | audio |
| dr_wav | single header (`src/third_party/`) | load .wav |
| Dear ImGui | v1.93.0-docking | ui (backends glfw + opengl3) |
| ImPlot | v1.1 | graphs |
| GLFW | 3.5.1 | window and input (only windows) |

## Demoreel
https://youtu.be/sQWkhd-xTRU

## Credits

- `preloaded_sound_funcs.h/.cc`: wave functions (sine, square, saw, triangle,
  kick and the drum break) and the preloaded table were generated with
  Claude (Anthropic) on my request, then reviewed, documented and integrated
  into the project by me.
- `src/third_party/dr_wav.h`: WAV decoding, by David Reid (https://github.com/mackron/dr_libs).

### Sound assets
- **Sounds**
  - `dnb_170bpm_mono.wav` (https://freesound.org).
  - `not_a_tuna_stereo.wav` (https://www.youtube.com/watch?v=EE-8loq2FvI&list=RDEE-8loq2FvI&start_radio=1) Tekken Tag Tournament 2 OST.
- **Layering** (`assets/layering/`): buscar en clase
- **Branching** (`assets/branching/`): "Basic Platformer music" by Vircon32 (Carra),
  CC-BY 4.0, https://opengameart.org/node/169184.
  Each world track was cut into separate intro and loop segments with Audacity.
