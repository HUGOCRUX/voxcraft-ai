# VoxCraft AI — Vocal Mixing Suite & AI Assistant (VST3 / AU / Standalone)

Plugin de mistura vocal completo multiplataforma (**Windows, macOS e Linux**), compatível com **FL Studio, Ableton Live, Logic Pro, Cubase, Studio One, Bitwig, REAPER** e outras DAWs.

## Módulos incluídos
1. **Tune:** Correção de afinação em tempo real (`Signalsmith Stretch 1.4.0`) com modo **Live** (baixa latência para gravar) e **Studio**, escolha de Tom/Escala, *Retune Speed* e **Octave Bend** (`-1 Oct` / `+1 Oct` com Formant & Mix).
2. **Cleanup:** De-esser dinâmico *split-band* com controlo de *Focus Hz* + Noise Gate com histerese suave para ruído de sala e respirações.
3. **Tone:** Espectro FFT ao vivo + curva EQ interativa desenhada sobre a voz, Low/High Cut, Low/Mid/High com nós arrastáveis, 8 caracteres de EQ e **Dynamic Air**.
4. **Dynamics:** Compressor em 6 caracteres (`Punch`, `Silk`, `Smooth`, `Warm`, `Dense`, `FET`), estágio **Magic Glue**, saturação **Tape** (oversampling 2x) e **Exciter**.
5. **Space:** 14 algoritmos de Reverb (FDN Hadamard 8 canais + *Shimmer* em `Sparkle`), Delay estéreo sincronizado ao BPM da DAW e **Vocal Ducking**.
6. **FX:** 2 slots simultâneos entre 10 efeitos (`Widener`, `Chorus`, `Wobble`, `Phaser`, `Ensemble`, `Distortion`, `Analog Warmth`, `Tube Drive`, `Lo-Fi Tape`, `Phone`) com routing pré ou pós Space (`+ SPACE`).
7. **VoxCraft Buddy (IA):** Analisa a tua voz localmente (nunca envia o áudio para servidores externos) e ajusta todos os módulos por linguagem natural em Português ou Inglês. Suporta:
   - **OpenAI** (`gpt-4.1-mini` / `gpt-4.1` com `json_schema` estrito — ideal para presets de artistas)
   - **Google Gemini** (`gemini-2.5-flash` — excelente com chave gratuita do Google AI Studio)
   - **Anthropic Claude** (`claude-sonnet-4-6`)
   - **Custom Proxy / Cloudflare Worker** (`backend/`) ou **Ollama** local
   - **Motor Offline Inteligente** embutido (funciona 100% sem internet e sem API Key!)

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
