# VoxCraft AI v4.0 — 3D Vocal Mixing Suite & AI Assistant (VST3 / AU / Standalone)

Plugin de mistura vocal completo multiplataforma (**Windows, macOS e Linux**), compatível com **FL Studio, Ableton Live, Logic Pro, Cubase, Studio One, Bitwig, REAPER** e outras DAWs, em **7 idiomas** (`PT-PT`, `PT-BR`, `EN`, `ES`, `FR`, `DE`, `IT`).

## Destaques VoxCraft AI v4.0
1. **Tune Pro:** Correção natural/formant-safe em tempo real (`Signalsmith Stretch 1.4.0`), modo **Live** (`~30ms`) e **Studio HQ** (`6x overlap`), leitor CRT gigante da nota detetada + agulha de *cents*, piano de 11 escalas + escala interativa e **Octave Bend** (`-1 Oct` / `+1 Oct`).
2. **Cleanup:** Osciloscópio CRT ao vivo com destaque de sibilância, contador clicável **ESSES CAUGHT**, indicador LED **GATE**, *Focus* fader tátil, De-Esser *split-band* e Gate suave.
3. **Tone:** Analisador FFT pré/pós + curva EQ interativa em brilho neon, faders táteis **LOW CUT / HIGH CUT**, 8 caracteres de EQ e **Dynamic Air**.
4. **Dynamics:** Medidor analógico CRT **VU Gain Reduction** com agulha, 6 caracteres de compressor (`Punch`, `Silk`, `Smooth`, `Warm`, `Dense`, `FET`), estágio **Magic Glue**, saturação **Tape** e **Exciter** (4x oversampling em Studio HQ).
5. **Space:** Medidores LED segmentados **REVERB** e **DELAY**, tempo sincronizado ao BPM da DAW (`ms`), coluna **DUCK** em direto, fader **DARK/BRIGHT** e 14 algoritmos FDN + Shimmer.
6. **FX Rack:** Ondas CRT duplas animadas + 2 slots simultâneos entre 10 efeitos com routing pré/pós Space (`+ SPACE`).
7. **VoxBot 3D & IA v4.0 + Biblioteca de 196 Presets + Favoritos (`★`):**
   - **196 Presets + 22 Eras de Artistas** (`JVKE`, `Bryant Barnes`, `XXXTENTACION 2016/2017/2018`, `Chris Grey`, `Alex Warren`, `Faouzia`, `The Weeknd`, `Drake`, `Travis Scott`, `ROSALÍA`, `Feid`, etc.) com pesquisa e Favoritos (`★`).
   - **IA Offline Smart v4.0** com tolerância a erros de escrita (*fuzzy matching*), fusão híbrida de 2 artistas (`JVKE + Bryant Barnes`), comandos multilingues, **Auto-Fix** diagnóstico, **Ditado TALK** e **Cloud AI** opcional (**OpenAI, Gemini, Claude, Cloudflare Proxy/Ollama**) com memória conversacional.

---

## Como compilar

### Windows (para testar no FL Studio)
Requisitos: Visual Studio 2022 (C++ Desktop Development) + CMake 3.22+ + Git.
```powershell
cmake -B build -A x64
cmake --build build --config Release --parallel
```
Depois copia `build\VoxCraftAI_artefacts\Release\VST3\VoxCraft AI.vst3` para:
`C:\Program Files\Common Files\VST3\`

No **FL Studio**: `Options -> Manage plugins -> Find installed plugins` e ativa **VoxCraft AI** num Mixer Insert!

### macOS (Apple Silicon + Intel Universal)
```bash
cmake -B build -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --config Release --parallel
```
Copia `VoxCraft AI.vst3` para `~/Library/Audio/Plug-Ins/VST3/` e `VoxCraft AI.component` para `~/Library/Audio/Plug-Ins/Components/`.

### Linux
```bash
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```
Copia `build/VoxCraftAI_artefacts/Release/VST3/VoxCraft AI.vst3` para `~/.vst3/`.
