# VoxCraft AI v5.0 — 3D Vocal Mixing Suite & AI Assistant (VST3 / AU / Standalone)

Plugin de mistura vocal completo multiplataforma (**Windows, macOS e Linux**), compatível com **FL Studio, Ableton Live, Logic Pro, Cubase, Studio One, Bitwig, REAPER** e outras DAWs, em **7 idiomas** (`PT-PT`, `PT-BR`, `EN`, `ES`, `FR`, `DE`, `IT`).

## Destaques VoxCraft AI v5.0
1. **VoxBot 3D Multi-Pose & Raios Mágicos + Consola CRT:** Mascote 3D renderizada em 6 poses dentro de cápsula cilíndrica vidrada com **raios elétricos animados** disparados para cada botão/controlo ajustado, **8 temas visuais harmónicos** e **painel inferior contextual** dinâmico que muda conforme a aba ativa (`AI Home`, `Tune`, `Cleanup`, `Tone`, `Dynamics`, `Space`, `FX`, `Voice DNA`, `Settings`).
2. **Tune Pro v5.0 (Ultra-Baixa Latência + Sem "2 Vozes"):**
   - Modo **Live (`~5 ms` TD-PSOLA pitch-synchronous)** para gravação em direto sem eco incómodo e **Studio HQ (`8x Overlap Signalsmith`)** com alinhamento exato do **Octave Bend**.
   - Controlo em série a **100%** (zero conflito de fase / zero efeito de voz duplicada), painel front-face limpo estilo console com botão **`AUTO-KEY (5s)`** dedicado (a análise **Voice DNA** nunca altera a tonalidade sozinha!) e secção **`PRO`** expansível.
3. **REC MUTE (Gravar Sem Te Ouvires):** Alterna diretamente no HUD da tela entre `OFF`, `AUTO REC` (silencia monitor só enquanto a DAW grava) e `MUTE LIVE`. *Dica FL Studio:* no canal do Mixer usa **External input only** na gravação para gravar a voz seca sem monitorização duplicada.
4. **Engenharia DSP Sénior:** De-Esser ZDF/SVF + Gate com lookahead Studio (2 ms), **Tone** com 2x Oversampling + corte dinâmico de lama (310 Hz), **Dynamics** com Sidechain HPF 110 Hz + saturação oversampled + True-Peak Limiter `4x` lookahead (1.5 ms), **Space** com ducking independente (**REV DUCK** e **DEL DUCK**), **FX** com interpolação Hermite e **Auto-Gain pós-gravação EBU R128**.
5. **257 Presets Auditados + IA Offline v5.0:** Biblioteca completa revista para afinação limpa e gain staging adequado (`The Neighbourhood`, `Michael Jackson + 4 Eras`, `Arctic Monkeys`, `Tame Impala`, `Daniel Caesar`, `Kendrick Lamar`, `Cigarettes After Sex`, `BGVs` e muito mais), Browser 2 painéis com filtros *Vibe* (`Natural`, `Hard Tune`, `Dark`, `Bright`, `Lo-Fi`, `Wide`), **Ditado TALK** e **Cloud AI** opcional (**OpenAI, Gemini, Claude, Cloudflare Proxy/Ollama**).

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
