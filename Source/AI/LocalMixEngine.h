#pragma once

#include "MixPromptBuilder.h"
#include "VocalAnalyzer.h"
#include "../Parameters.h"
#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <vector>

namespace voxcraft::ai
{

class LocalMixEngine
{
public:
    static AIMixResult process(const juce::String& request,
                               const VocalProfile& profile,
                               const juce::AudioProcessorValueTreeState& apvts)
    {
        AIMixResult res;
        res.success = true;
        res.usedCloud = false;
        res.providerLabel = "Offline Smart Engine";

        const juce::String lower = request.toLowerCase();
        const bool isPt = detectPortuguese(lower);

        auto currentVal = [&](const char* pid) -> float
        {
            if (auto* p = apvts.getRawParameterValue(pid))
                return p->load();
            if (const auto* spec = voxcraft::params::findSpec(pid))
                return spec->defaultVal;
            return 0.0f;
        };

        auto setParam = [&](const char* pid, float val)
        {
            if (const auto* spec = voxcraft::params::findSpec(pid))
                res.parameterChanges[pid] = voxcraft::params::clampSpecValue(*spec, val);
        };

        auto deltaParam = [&](const char* pid, float delta)
        {
            const float cur = res.parameterChanges.count(pid)
                ? res.parameterChanges[pid]
                : currentVal(pid);
            setParam(pid, cur + delta);
        };

        std::vector<juce::String> notes;

        // 1. Check if the user asked for an Artist or Genre full chain
        const bool matchedFull = applyArtistOrGenreArchetype(lower, setParam, notes, isPt);

        if (matchedFull)
        {
            // Adapt the chosen archetype to the user's measured vocal acoustics
            compensateForVoice(profile, res.parameterChanges, apvts, notes, isPt);
        }

        // 2. Parse explicit key & scale in PT/EN (e.g. "em F# menor", "in C minor", "A#m")
        applyKeyAndScale(lower, setParam, notes, isPt);

        // 3. Apply incremental / bug-fix / FX tweaks (both standalone AND layered on top of an artist request!)
        applyIncrementalTweaks(lower, currentVal, setParam, deltaParam, profile, notes, isPt);

        // 4. If user asked generally to "mix my vocal" / "mistura a minha voz" / "analyze"
        if (res.parameterChanges.empty())
        {
            applyBaselineProChain(setParam);
            compensateForVoice(profile, res.parameterChanges, apvts, notes, isPt);
            notes.push_back(isPt
                ? "Cadeia vocal profissional equilibrada para a tua voz"
                : "Balanced pro vocal chain tailored to your voice");
        }

        // Build concise friendly response
        juce::String reply;
        for (size_t i = 0; i < notes.size() && i < 3; ++i)
        {
            if (i > 0) reply << " • ";
            reply << notes[i];
        }
        if (reply.isEmpty())
            reply = isPt ? "Ajustei a cadeia vocal conforme pediste." : "Updated your vocal chain as requested.";
        else
            reply << ".";

        res.replyText = reply;
        return res;
    }

private:
    static bool detectPortuguese(const juce::String& lower)
    {
        static const std::array<const char*, 24> ptWords {
            "mais ", "menos ", "voz", "vocal ", "estilo", "com ", "sem ", "para ",
            "faz ", "quero", "mistura", "agudos", "graves", "brilho", "quente",
            "respira", "sibil", "efeito", "telefone", "menor", "maior", "sustenido",
            "minha", "muito"
        };
        for (const char* w : ptWords)
        {
            if (lower.contains(w))
                return true;
        }
        return false;
    }

    template <typename SetFn>
    static void applyBaselineProChain(SetFn& setParam)
    {
        setParam(voxcraft::params::ids::tuneOn, 1.0f);
        setParam(voxcraft::params::ids::tuneRetuneSpeed, 30.0f);
        setParam(voxcraft::params::ids::tuneBendOctave, 1.0f); // Off
        setParam(voxcraft::params::ids::tuneBendMix, 0.0f);

        setParam(voxcraft::params::ids::cleanupOn, 1.0f);
        setParam(voxcraft::params::ids::deesserAmount, 32.0f);
        setParam(voxcraft::params::ids::deesserFocus, 6800.0f);
        setParam(voxcraft::params::ids::gateThreshold, -56.0f);
        setParam(voxcraft::params::ids::gateAmount, 35.0f);

        setParam(voxcraft::params::ids::toneOn, 1.0f);
        setParam(voxcraft::params::ids::eqCharacter, 1.0f); // Modern
        setParam(voxcraft::params::ids::eqLowCut, 90.0f);
        setParam(voxcraft::params::ids::eqHighCut, 18000.0f);
        setParam(voxcraft::params::ids::eqLowGain, -1.0f);
        setParam(voxcraft::params::ids::eqMidFreq, 380.0f);
        setParam(voxcraft::params::ids::eqMidGain, -1.5f);
        setParam(voxcraft::params::ids::eqMidQ, 1.3f);
        setParam(voxcraft::params::ids::eqHighGain, 2.0f);
        setParam(voxcraft::params::ids::eqAir, 25.0f);

        setParam(voxcraft::params::ids::dynamicsOn, 1.0f);
        setParam(voxcraft::params::ids::compCharacter, 0.0f); // Punch
        setParam(voxcraft::params::ids::compAmount, 42.0f);
        setParam(voxcraft::params::ids::glueAmount, 28.0f);
        setParam(voxcraft::params::ids::tapeAmount, 18.0f);
        setParam(voxcraft::params::ids::exciterAmount, 20.0f);

        setParam(voxcraft::params::ids::spaceOn, 1.0f);
        setParam(voxcraft::params::ids::reverbType, 1.0f); // Short Plate
        setParam(voxcraft::params::ids::reverbMix, 16.0f);
        setParam(voxcraft::params::ids::reverbTime, 1.4f);
        setParam(voxcraft::params::ids::reverbTone, 5.0f);
        setParam(voxcraft::params::ids::delayOn, 0.0f);
        setParam(voxcraft::params::ids::spaceDuck, 40.0f);

        setParam(voxcraft::params::ids::fxOn, 0.0f);
        setParam(voxcraft::params::ids::fx1Type, 0.0f);
        setParam(voxcraft::params::ids::fx2Type, 0.0f);
    }

    template <typename SetFn>
    static bool applyArtistOrGenreArchetype(const juce::String& q, SetFn& setParam,
                                            std::vector<juce::String>& notes, bool isPt)
    {
        auto hit = [&](std::initializer_list<const char*> keys) -> bool
        {
            for (const char* k : keys)
                if (q.contains(k)) return true;
            return false;
        };

        // ---- DON TOLIVER / TRAVIS SCOTT / MELODIC PSYCHE TRAP ----
        if (hit({ "don toliver", "travis", "scott", "astroworld", "utopia", "cactus" }))
        {
            applyBaselineProChain(setParam);
            setParam(voxcraft::params::ids::tuneScale, 2.0f); // Minor
            setParam(voxcraft::params::ids::tuneRetuneSpeed, q.contains("don toliver") ? 86.0f : 92.0f);
            setParam(voxcraft::params::ids::eqCharacter, 1.0f); // Modern
            setParam(voxcraft::params::ids::eqLowCut, 95.0f);
            setParam(voxcraft::params::ids::eqHighGain, 2.5f);
            setParam(voxcraft::params::ids::eqAir, 32.0f);
            setParam(voxcraft::params::ids::compCharacter, 5.0f); // FET
            setParam(voxcraft::params::ids::compAmount, 58.0f);
            setParam(voxcraft::params::ids::glueAmount, 36.0f);
            setParam(voxcraft::params::ids::tapeAmount, 28.0f);
            setParam(voxcraft::params::ids::exciterAmount, 26.0f);
            setParam(voxcraft::params::ids::reverbType, 2.0f); // Dark Hall
            setParam(voxcraft::params::ids::reverbMix, 30.0f);
            setParam(voxcraft::params::ids::reverbTime, 2.9f);
            setParam(voxcraft::params::ids::reverbTone, -22.0f);
            setParam(voxcraft::params::ids::delayOn, 1.0f);
            setParam(voxcraft::params::ids::delaySyncDiv, 7.0f); // 1/8D
            setParam(voxcraft::params::ids::delayMix, 18.0f);
            setParam(voxcraft::params::ids::delayFeedback, 34.0f);
            setParam(voxcraft::params::ids::delayTone, -35.0f);
            setParam(voxcraft::params::ids::spaceDuck, 58.0f);
            setParam(voxcraft::params::ids::fxOn, 1.0f);
            setParam(voxcraft::params::ids::fx1Type, 2.0f); // Chorus
            setParam(voxcraft::params::ids::fx1Amount, 22.0f);
            setParam(voxcraft::params::ids::fx1PostSpace, 0.0f);
            setParam(voxcraft::params::ids::fx2Type, 1.0f); // Widener
            setParam(voxcraft::params::ids::fx2Amount, 28.0f);
            setParam(voxcraft::params::ids::fx2PostSpace, 1.0f);
            notes.push_back(isPt ? "Cadeia estilo Travis/Don Toliver (hard-tune, Dark Hall, delay 1/8D + chorus)"
                                 : "Travis/Don Toliver style chain (hard-tune, Dark Hall, 1/8D delay + chorus)");
            return true;
        }

        // ---- PLAYBOI CARTI / YEAT / RAGE ----
        if (hit({ "playboi", "carti", "yeat", "ken carson", "rage", "opium" }))
        {
            applyBaselineProChain(setParam);
            setParam(voxcraft::params::ids::tuneScale, 2.0f); // Minor
            setParam(voxcraft::params::ids::tuneRetuneSpeed, 96.0f);
            if (q.contains("yeat"))
            {
                setParam(voxcraft::params::ids::tuneBendOctave, 0.0f); // -1 Oct subtle layer
                setParam(voxcraft::params::ids::tuneBendFormant, -2.0f);
                setParam(voxcraft::params::ids::tuneBendMix, 16.0f);
            }
            setParam(voxcraft::params::ids::eqCharacter, 2.0f); // Clarity
            setParam(voxcraft::params::ids::eqLowCut, 108.0f);
            setParam(voxcraft::params::ids::eqMidFreq, 2400.0f);
            setParam(voxcraft::params::ids::eqMidGain, 2.2f);
            setParam(voxcraft::params::ids::eqHighGain, 3.2f);
            setParam(voxcraft::params::ids::eqAir, 35.0f);
            setParam(voxcraft::params::ids::compCharacter, 4.0f); // Dense
            setParam(voxcraft::params::ids::compAmount, 66.0f);
            setParam(voxcraft::params::ids::glueAmount, 42.0f);
            setParam(voxcraft::params::ids::tapeAmount, 22.0f);
            setParam(voxcraft::params::ids::exciterAmount, 34.0f);
            setParam(voxcraft::params::ids::reverbType, 5.0f); // Plate
            setParam(voxcraft::params::ids::reverbMix, 20.0f);
            setParam(voxcraft::params::ids::reverbTime, 1.8f);
            setParam(voxcraft::params::ids::reverbTone, -10.0f);
            setParam(voxcraft::params::ids::delayOn, 1.0f);
            setParam(voxcraft::params::ids::delaySyncDiv, 3.0f); // 1/4
            setParam(voxcraft::params::ids::delayMix, 15.0f);
            setParam(voxcraft::params::ids::delayFeedback, 28.0f);
            setParam(voxcraft::params::ids::spaceDuck, 62.0f);
            setParam(voxcraft::params::ids::fxOn, 1.0f);
            setParam(voxcraft::params::ids::fx1Type, 8.0f); // Tube Drive
            setParam(voxcraft::params::ids::fx1Amount, 26.0f);
            setParam(voxcraft::params::ids::fx2Type, 1.0f); // Widener
            setParam(voxcraft::params::ids::fx2Amount, 35.0f);
            notes.push_back(isPt ? "Vibe Carti/Yeat (tune agressivo, compressão densa, Tube Drive + Widener)"
                                 : "Carti/Yeat rage chain (hard-tune, dense FET comp, Tube Drive + Widener)");
            return true;
        }

        // ---- DRAKE / BRYSON TILLER / NAV / WARM DARK TRAP-R&B ----
        if (hit({ "drake", "ovo", "bryson", "tiller", "nav", "partynextdoor", "lithe", "esdeekid" }))
        {
            applyBaselineProChain(setParam);
            setParam(voxcraft::params::ids::tuneScale, 2.0f);
            setParam(voxcraft::params::ids::tuneRetuneSpeed, 64.0f);
            setParam(voxcraft::params::ids::eqCharacter, 5.0f); // Tube
            setParam(voxcraft::params::ids::eqLowCut, 82.0f);
            setParam(voxcraft::params::ids::eqHighCut, 14500.0f);
            setParam(voxcraft::params::ids::eqLowGain, 1.5f);
            setParam(voxcraft::params::ids::eqMidFreq, 340.0f);
            setParam(voxcraft::params::ids::eqMidGain, -2.0f);
            setParam(voxcraft::params::ids::eqHighGain, 1.0f);
            setParam(voxcraft::params::ids::eqAir, 14.0f);
            setParam(voxcraft::params::ids::compCharacter, 3.0f); // Warm
            setParam(voxcraft::params::ids::compAmount, 50.0f);
            setParam(voxcraft::params::ids::glueAmount, 36.0f);
            setParam(voxcraft::params::ids::tapeAmount, 34.0f);
            setParam(voxcraft::params::ids::exciterAmount, 12.0f);
            setParam(voxcraft::params::ids::reverbType, 2.0f); // Dark Hall
            setParam(voxcraft::params::ids::reverbMix, 22.0f);
            setParam(voxcraft::params::ids::reverbTime, 2.1f);
            setParam(voxcraft::params::ids::reverbTone, -38.0f);
            setParam(voxcraft::params::ids::delayOn, 1.0f);
            setParam(voxcraft::params::ids::delaySyncDiv, 3.0f); // 1/4
            setParam(voxcraft::params::ids::delayMix, 14.0f);
            setParam(voxcraft::params::ids::delayFeedback, 26.0f);
            setParam(voxcraft::params::ids::delayTone, -45.0f);
            setParam(voxcraft::params::ids::spaceDuck, 52.0f);
            setParam(voxcraft::params::ids::fxOn, 1.0f);
            setParam(voxcraft::params::ids::fx1Type, 7.0f); // Analog Warmth
            setParam(voxcraft::params::ids::fx1Amount, 22.0f);
            notes.push_back(isPt ? "Estilo Drake/OVO (quente, fita analógica, Dark Hall suave)"
                                 : "Drake/OVO style chain (warm low-mids, tape warmth, dark filtered reverb)");
            return true;
        }

        // ---- JUICE WRLD / THE KID LAROI / LIL UZI / EMO MELODIC RAP ----
        if (hit({ "juice", "wrld", "laroi", "lil uzi", "post malone", "melodic rap", "emo rap" }))
        {
            applyBaselineProChain(setParam);
            setParam(voxcraft::params::ids::tuneScale, 2.0f);
            setParam(voxcraft::params::ids::tuneRetuneSpeed, 84.0f);
            setParam(voxcraft::params::ids::eqCharacter, 1.0f); // Modern
            setParam(voxcraft::params::ids::eqLowCut, 96.0f);
            setParam(voxcraft::params::ids::eqHighGain, 2.8f);
            setParam(voxcraft::params::ids::eqAir, 42.0f);
            setParam(voxcraft::params::ids::compCharacter, 0.0f); // Punch
            setParam(voxcraft::params::ids::compAmount, 54.0f);
            setParam(voxcraft::params::ids::glueAmount, 32.0f);
            setParam(voxcraft::params::ids::tapeAmount, 16.0f);
            setParam(voxcraft::params::ids::exciterAmount, 28.0f);
            setParam(voxcraft::params::ids::reverbType, 9.0f); // Clear Hall
            setParam(voxcraft::params::ids::reverbMix, 26.0f);
            setParam(voxcraft::params::ids::reverbTime, 2.5f);
            setParam(voxcraft::params::ids::reverbTone, 12.0f);
            setParam(voxcraft::params::ids::delayOn, 1.0f);
            setParam(voxcraft::params::ids::delaySyncDiv, 4.0f); // 1/4D
            setParam(voxcraft::params::ids::delayMix, 17.0f);
            setParam(voxcraft::params::ids::delayFeedback, 32.0f);
            setParam(voxcraft::params::ids::spaceDuck, 55.0f);
            setParam(voxcraft::params::ids::fxOn, 1.0f);
            setParam(voxcraft::params::ids::fx1Type, 1.0f); // Widener
            setParam(voxcraft::params::ids::fx1Amount, 28.0f);
            notes.push_back(isPt ? "Melodic Rap estilo Juice WRLD/Uzi (tune melódico, brilho + Clear Hall)"
                                 : "Melodic Rap Juice WRLD/Uzi style (melodic tune, bright air + Clear Hall)");
            return true;
        }

        // ---- THE WEEKND / JUSTIN BIEBER / ARIANA / MODERN POP ----
        if (hit({ "weeknd", "bieber", "ariana", "dua lipa", "pop", "taylor", "olivia", "harry styles" }))
        {
            applyBaselineProChain(setParam);
            setParam(voxcraft::params::ids::tuneRetuneSpeed, 45.0f);
            setParam(voxcraft::params::ids::eqCharacter, 6.0f); // Uptown
            setParam(voxcraft::params::ids::eqLowCut, 92.0f);
            setParam(voxcraft::params::ids::eqHighGain, 3.0f);
            setParam(voxcraft::params::ids::eqAir, 52.0f);
            setParam(voxcraft::params::ids::compCharacter, 1.0f); // Silk
            setParam(voxcraft::params::ids::compAmount, 48.0f);
            setParam(voxcraft::params::ids::glueAmount, 38.0f);
            setParam(voxcraft::params::ids::tapeAmount, 12.0f);
            setParam(voxcraft::params::ids::exciterAmount, 30.0f);
            setParam(voxcraft::params::ids::reverbType, 7.0f); // Bright Hall
            setParam(voxcraft::params::ids::reverbMix, 20.0f);
            setParam(voxcraft::params::ids::reverbTime, 1.85f);
            setParam(voxcraft::params::ids::reverbTone, 24.0f);
            setParam(voxcraft::params::ids::delayOn, 1.0f);
            setParam(voxcraft::params::ids::delaySyncDiv, 6.0f); // 1/8
            setParam(voxcraft::params::ids::delayMix, 12.0f);
            setParam(voxcraft::params::ids::delayFeedback, 24.0f);
            setParam(voxcraft::params::ids::spaceDuck, 48.0f);
            setParam(voxcraft::params::ids::fxOn, 1.0f);
            setParam(voxcraft::params::ids::fx1Type, 1.0f); // Widener
            setParam(voxcraft::params::ids::fx1Amount, 22.0f);
            notes.push_back(isPt ? "Pop cristalino estilo The Weeknd/Bieber (Air brilhante, Silk comp + Bright Hall)"
                                 : "Polished Pop Weeknd/Bieber style (glossy air, Silk comp + Bright Hall)");
            return true;
        }

        // ---- SZA / FRANK OCEAN / R&B ----
        if (hit({ "sza", "frank ocean", "r&b", "rnb", "soul", "daniel caesar", "summer walker", "giveon" }))
        {
            applyBaselineProChain(setParam);
            setParam(voxcraft::params::ids::tuneRetuneSpeed, 38.0f);
            setParam(voxcraft::params::ids::eqCharacter, 5.0f); // Tube
            setParam(voxcraft::params::ids::eqLowCut, 78.0f);
            setParam(voxcraft::params::ids::eqLowGain, 1.8f);
            setParam(voxcraft::params::ids::eqHighGain, 1.8f);
            setParam(voxcraft::params::ids::eqAir, 30.0f);
            setParam(voxcraft::params::ids::compCharacter, 1.0f); // Silk
            setParam(voxcraft::params::ids::compAmount, 44.0f);
            setParam(voxcraft::params::ids::glueAmount, 36.0f);
            setParam(voxcraft::params::ids::tapeAmount, 32.0f);
            setParam(voxcraft::params::ids::exciterAmount, 18.0f);
            setParam(voxcraft::params::ids::reverbType, 5.0f); // Plate
            setParam(voxcraft::params::ids::reverbMix, 24.0f);
            setParam(voxcraft::params::ids::reverbTime, 2.0f);
            setParam(voxcraft::params::ids::reverbTone, -8.0f);
            setParam(voxcraft::params::ids::delayOn, 1.0f);
            setParam(voxcraft::params::ids::delaySyncDiv, 3.0f); // 1/4
            setParam(voxcraft::params::ids::delayMix, 11.0f);
            setParam(voxcraft::params::ids::spaceDuck, 45.0f);
            setParam(voxcraft::params::ids::fxOn, 1.0f);
            setParam(voxcraft::params::ids::fx1Type, 7.0f); // Analog Warmth
            setParam(voxcraft::params::ids::fx1Amount, 24.0f);
            notes.push_back(isPt ? "R&B quente estilo SZA/Frank Ocean (Tube EQ, fita e Plate sedoso)"
                                 : "Warm R&B SZA/Frank Ocean style (Tube warmth, Silk comp + lush Plate)");
            return true;
        }

        // ---- BILLIE EILISH / CIGARETTES AFTER SEX / ACOUSTIC / BALLAD ----
        if (hit({ "billie", "eilish", "cigarettes", "acoustic", "acústic", "ballad", "balada", "intimate", "íntim" }))
        {
            applyBaselineProChain(setParam);
            setParam(voxcraft::params::ids::tuneRetuneSpeed, 14.0f);
            setParam(voxcraft::params::ids::eqCharacter, 3.0f); // Classic
            setParam(voxcraft::params::ids::eqLowCut, 70.0f);
            setParam(voxcraft::params::ids::eqLowGain, 2.2f);
            setParam(voxcraft::params::ids::eqHighGain, 0.8f);
            setParam(voxcraft::params::ids::eqAir, 26.0f);
            setParam(voxcraft::params::ids::compCharacter, 2.0f); // Smooth
            setParam(voxcraft::params::ids::compAmount, 34.0f);
            setParam(voxcraft::params::ids::glueAmount, 28.0f);
            setParam(voxcraft::params::ids::tapeAmount, 25.0f);
            setParam(voxcraft::params::ids::exciterAmount, 10.0f);
            const bool dreamy = hit({ "cigarettes", "ballad", "balada" });
            setParam(voxcraft::params::ids::reverbType, dreamy ? 8.0f : 12.0f); // Chamber or Ambiance
            setParam(voxcraft::params::ids::reverbMix, dreamy ? 28.0f : 13.0f);
            setParam(voxcraft::params::ids::reverbTime, dreamy ? 2.6f : 1.0f);
            setParam(voxcraft::params::ids::reverbTone, -14.0f);
            setParam(voxcraft::params::ids::spaceDuck, 30.0f);
            setParam(voxcraft::params::ids::fxOn, dreamy ? 1.0f : 0.0f);
            setParam(voxcraft::params::ids::fx1Type, 5.0f); // Ensemble
            setParam(voxcraft::params::ids::fx1Amount, dreamy ? 18.0f : 0.0f);
            notes.push_back(isPt ? "Som íntimo e orgânico (afinação natural, Smooth comp + ambiência suave)"
                                 : "Intimate organic vocal (natural tune, Smooth comp + warm space)");
            return true;
        }

        // ---- BAD BUNNY / REGGAETON / AFROBEATS ----
        if (hit({ "bad bunny", "reggaeton", "afrobeat", "burna", "wizkid", "tems", "latin" }))
        {
            applyBaselineProChain(setParam);
            setParam(voxcraft::params::ids::tuneRetuneSpeed, 76.0f);
            setParam(voxcraft::params::ids::eqCharacter, 1.0f); // Modern
            setParam(voxcraft::params::ids::eqLowCut, 92.0f);
            setParam(voxcraft::params::ids::eqHighGain, 2.4f);
            setParam(voxcraft::params::ids::eqAir, 36.0f);
            setParam(voxcraft::params::ids::compCharacter, 0.0f); // Punch
            setParam(voxcraft::params::ids::compAmount, 52.0f);
            setParam(voxcraft::params::ids::glueAmount, 34.0f);
            setParam(voxcraft::params::ids::tapeAmount, 22.0f);
            setParam(voxcraft::params::ids::reverbType, 1.0f); // Short Plate
            setParam(voxcraft::params::ids::reverbMix, 19.0f);
            setParam(voxcraft::params::ids::reverbTime, 1.45f);
            setParam(voxcraft::params::ids::delayOn, 1.0f);
            setParam(voxcraft::params::ids::delaySyncDiv, 6.0f); // 1/8
            setParam(voxcraft::params::ids::delayMix, 15.0f);
            setParam(voxcraft::params::ids::spaceDuck, 52.0f);
            notes.push_back(isPt ? "Cadeia Urbana/Reggaeton/Afrobeats (Punch + Short Plate + delay rítmico)"
                                 : "Urban/Reggaeton/Afrobeats chain (Punch comp + Short Plate + tight delay)");
            return true;
        }

        // ---- LIL BABY / FUTURE / GUNNA / KENDRICK / TRAP / HIP-HOP / DRILL ----
        if (hit({ "trap", "hip hop", "hip-hop", "rap", "drill", "lil baby", "future", "gunna", "kendrick", "21 savage" }))
        {
            applyBaselineProChain(setParam);
            const bool isHardRap = hit({ "kendrick", "drill", "21 savage" });
            setParam(voxcraft::params::ids::tuneRetuneSpeed, isHardRap ? 28.0f : 80.0f);
            setParam(voxcraft::params::ids::eqCharacter, 2.0f); // Clarity
            setParam(voxcraft::params::ids::eqLowCut, 102.0f);
            setParam(voxcraft::params::ids::eqMidFreq, 3000.0f);
            setParam(voxcraft::params::ids::eqMidGain, 2.0f);
            setParam(voxcraft::params::ids::eqHighGain, 2.2f);
            setParam(voxcraft::params::ids::eqAir, 28.0f);
            setParam(voxcraft::params::ids::compCharacter, 5.0f); // FET
            setParam(voxcraft::params::ids::compAmount, 60.0f);
            setParam(voxcraft::params::ids::glueAmount, 36.0f);
            setParam(voxcraft::params::ids::tapeAmount, 20.0f);
            setParam(voxcraft::params::ids::exciterAmount, 24.0f);
            setParam(voxcraft::params::ids::reverbType, q.contains("dark") ? 2.0f : 4.0f); // Dark Hall or Room
            setParam(voxcraft::params::ids::reverbMix, q.contains("dark") ? 24.0f : 14.0f);
            setParam(voxcraft::params::ids::reverbTime, q.contains("dark") ? 2.2f : 1.1f);
            setParam(voxcraft::params::ids::delayOn, 1.0f);
            setParam(voxcraft::params::ids::delaySyncDiv, 11.0f); // Slap or 1/4
            setParam(voxcraft::params::ids::delayMix, 12.0f);
            setParam(voxcraft::params::ids::spaceDuck, 58.0f);
            notes.push_back(isPt ? "Cadeia Trap/Hip-Hop com presença frontal (FET comp + corte limpo)"
                                 : "Modern Trap/Rap vocal chain (forward FET comp + tight room/slap)");
            return true;
        }

        // ---- ROCK / INDIE / PUNK ----
        if (hit({ "rock", "indie", "punk", "metal", "grunge" }))
        {
            applyBaselineProChain(setParam);
            setParam(voxcraft::params::ids::tuneRetuneSpeed, 18.0f);
            setParam(voxcraft::params::ids::eqCharacter, 7.0f); // Contour
            setParam(voxcraft::params::ids::eqLowCut, 110.0f);
            setParam(voxcraft::params::ids::eqMidFreq, 2200.0f);
            setParam(voxcraft::params::ids::eqMidGain, 2.5f);
            setParam(voxcraft::params::ids::compCharacter, 5.0f); // FET
            setParam(voxcraft::params::ids::compAmount, 62.0f);
            setParam(voxcraft::params::ids::tapeAmount, 42.0f);
            setParam(voxcraft::params::ids::exciterAmount, 28.0f);
            setParam(voxcraft::params::ids::reverbType, 11.0f); // Vintage
            setParam(voxcraft::params::ids::reverbMix, 15.0f);
            setParam(voxcraft::params::ids::delayOn, 1.0f);
            setParam(voxcraft::params::ids::delaySyncDiv, 11.0f); // Slap
            setParam(voxcraft::params::ids::delayMix, 18.0f);
            setParam(voxcraft::params::ids::fxOn, 1.0f);
            setParam(voxcraft::params::ids::fx1Type, 8.0f); // Tube Drive
            setParam(voxcraft::params::ids::fx1Amount, 24.0f);
            notes.push_back(isPt ? "Voz Rock/Indie com garra (FET + Tube Drive + Slap Delay)"
                                 : "Rock/Indie gritty vocal (FET punch + Tube Drive + Vintage Slap)");
            return true;
        }

        return false;
    }

    static void compensateForVoice(const VocalProfile& p,
                                   std::map<juce::String, float>& changes,
                                   const juce::AudioProcessorValueTreeState& apvts,
                                   std::vector<juce::String>& notes,
                                   bool isPt)
    {
        if (! p.hasSignal)
            return;

        auto getVal = [&](const char* pid) -> float
        {
            if (changes.count(pid)) return changes[pid];
            if (auto* raw = apvts.getRawParameterValue(pid)) return raw->load();
            return 0.0f;
        };
        auto setVal = [&](const char* pid, float v)
        {
            if (const auto* s = voxcraft::params::findSpec(pid))
                changes[pid] = voxcraft::params::clampSpecValue(*s, v);
        };

        // 1. Sibilance compensation
        if (p.sibilanceDb > -5.5f)
        {
            setVal(voxcraft::params::ids::deesserFocus, p.sibilancePeakHz);
            const float targetAmt = std::max(getVal(voxcraft::params::ids::deesserAmount),
                                             std::clamp(42.0f + (p.sibilanceDb + 5.5f) * 6.0f, 40.0f, 82.0f));
            setVal(voxcraft::params::ids::deesserAmount, targetAmt);
        }

        // 2. Low-end boom / thin compensation
        if (p.lowBoomDb > 4.0f)
        {
            setVal(voxcraft::params::ids::eqLowCut, std::max(getVal(voxcraft::params::ids::eqLowCut), 112.0f));
            setVal(voxcraft::params::ids::eqLowGain, getVal(voxcraft::params::ids::eqLowGain) - 2.2f);
        }
        else if (p.lowBoomDb < -4.0f)
        {
            setVal(voxcraft::params::ids::eqLowCut, std::min(getVal(voxcraft::params::ids::eqLowCut), 75.0f));
            setVal(voxcraft::params::ids::eqLowGain, getVal(voxcraft::params::ids::eqLowGain) + 2.0f);
        }

        // 3. Noise/breaths floor compensation
        if (p.noiseFloorDb > -52.0f && p.noiseFloorDb < -18.0f)
        {
            setVal(voxcraft::params::ids::gateThreshold, std::clamp(p.noiseFloorDb + 6.0f, -65.0f, -28.0f));
            setVal(voxcraft::params::ids::gateAmount, std::max(getVal(voxcraft::params::ids::gateAmount), 50.0f));
        }

        // 4. Dynamic jumps compensation
        if (p.dynamicSpreadDb > 6.5f)
        {
            setVal(voxcraft::params::ids::compAmount, std::max(getVal(voxcraft::params::ids::compAmount), 56.0f));
            setVal(voxcraft::params::ids::glueAmount, std::max(getVal(voxcraft::params::ids::glueAmount), 36.0f));
        }

        // 5. Key auto-fill if detected strongly and scale isn't Chromatic
        if (p.keyConfidence > 0.40f && ! changes.count(voxcraft::params::ids::tuneKey))
        {
            setVal(voxcraft::params::ids::tuneKey, static_cast<float>(p.detectedKey));
            setVal(voxcraft::params::ids::tuneScale, static_cast<float>(p.detectedScale));
        }

        notes.push_back(isPt ? "Adaptado à tua voz (" + juce::String(static_cast<int>(p.sibilancePeakHz)) + " Hz de-ess)"
                             : "Tailored to your vocal take");
    }

    template <typename SetFn>
    static void applyKeyAndScale(const juce::String& q, SetFn& setParam,
                                 std::vector<juce::String>& notes, bool isPt)
    {
        struct KeyAlias { const char* token; int idx; };
        static constexpr std::array<KeyAlias, 24> aliases {{
            { "c#", 1 }, { "db", 1 }, { "d#", 3 }, { "eb", 3 }, { "f#", 6 }, { "gb", 6 },
            { "g#", 8 }, { "ab", 8 }, { "a#", 10 }, { "bb", 10 },
            { "dó#", 1 }, { "do#", 1 }, { "ré#", 3 }, { "re#", 3 }, { "fá#", 6 }, { "fa#", 6 },
            { "sol#", 8 }, { "lá#", 10 }, { "la#", 10 },
            { "dó", 0 }, { "ré", 2 }, { "fá", 5 }, { "sol", 7 }, { "lá", 9 }
        }};

        int foundKey = -1;
        for (const auto& a : aliases)
        {
            if (q.contains(" " + juce::String(a.token)) || q.startsWith(a.token))
            {
                foundKey = a.idx;
                break;
            }
        }

        if (foundKey < 0)
        {
            // Single-letter notes surrounded by boundaries (e.g., "in c minor", "em a menor", "key g")
            static constexpr std::array<KeyAlias, 7> letters {{
                { "c", 0 }, { "d", 2 }, { "e", 4 }, { "f", 5 }, { "g", 7 }, { "a", 9 }, { "b", 11 }
            }};
            for (const auto& l : letters)
            {
                const juce::String k(l.token);
                if (q.contains("in " + k + " ") || q.contains("em " + k + " ")
                    || q.contains("key " + k) || q.contains("tom " + k)
                    || q.contains(" " + k + "m ") || q.endsWith(" " + k + "m")
                    || q.contains(" " + k + " minor") || q.contains(" " + k + " major")
                    || q.contains(" " + k + " menor") || q.contains(" " + k + " maior"))
                {
                    foundKey = l.idx;
                    break;
                }
            }
        }

        int foundScale = -1;
        if (q.contains("minor") || q.contains("menor") || q.contains(" m ") || q.endsWith("m"))
            foundScale = 2;
        else if (q.contains("major") || q.contains("maior"))
            foundScale = 1;
        else if (q.contains("chromatic") || q.contains("cromát") || q.contains("cromatic"))
            foundScale = 0;

        if (foundKey >= 0)
        {
            setParam(voxcraft::params::ids::tuneOn, 1.0f);
            setParam(voxcraft::params::ids::tuneKey, static_cast<float>(foundKey));
            if (foundScale < 0)
                foundScale = 2; // default minor if key named without mode
        }
        if (foundScale >= 0)
        {
            setParam(voxcraft::params::ids::tuneOn, 1.0f);
            setParam(voxcraft::params::ids::tuneScale, static_cast<float>(foundScale));
        }

        if (foundKey >= 0 || foundScale >= 0)
        {
            const auto& keys = voxcraft::params::keyChoices();
            const auto& scales = voxcraft::params::scaleChoices();
            const juce::String kStr = (foundKey >= 0) ? keys[static_cast<size_t>(foundKey)] : "Key";
            const juce::String sStr = (foundScale >= 0) ? scales[static_cast<size_t>(foundScale)] : "";
            notes.push_back((isPt ? "Afinação em " : "Tuned to ") + kStr + " " + sStr);
        }
    }

    template <typename CurFn, typename SetFn, typename DeltaFn>
    static void applyIncrementalTweaks(const juce::String& q,
                                       CurFn& cur, SetFn& setParam, DeltaFn& deltaParam,
                                       const VocalProfile& profile,
                                       std::vector<juce::String>& notes, bool isPt)
    {
        auto hit = [&](std::initializer_list<const char*> keys) -> bool
        {
            for (const char* k : keys)
                if (q.contains(k)) return true;
            return false;
        };

        // Sibilance / Harshness
        if (hit({ "s's", "ss", "sibil", "ess", "harsh", "estrident", "chiad", "ásper", "asper" }))
        {
            setParam(voxcraft::params::ids::cleanupOn, 1.0f);
            if (profile.hasSignal)
                setParam(voxcraft::params::ids::deesserFocus, profile.sibilancePeakHz);
            deltaParam(voxcraft::params::ids::deesserAmount, 28.0f);
            if (hit({ "harsh", "estrident", "ásper", "asper" }))
            {
                deltaParam(voxcraft::params::ids::eqHighGain, -1.6f);
                deltaParam(voxcraft::params::ids::eqAir, -12.0f);
                deltaParam(voxcraft::params::ids::eqMidFreq, 3200.0f);
                deltaParam(voxcraft::params::ids::eqMidGain, -2.0f);
            }
            notes.push_back(isPt ? "Sibilância e aspereza suavizadas" : "Esses and harshness softened");
        }

        // Boomy / Muddy low-end
        if (hit({ "boomy", "muito grave", "excesso de grave", "muddy", "lama", "abafad", "grave demais", "boom" }))
        {
            setParam(voxcraft::params::ids::toneOn, 1.0f);
            deltaParam(voxcraft::params::ids::eqLowCut, 25.0f);
            deltaParam(voxcraft::params::ids::eqLowGain, -2.5f);
            setParam(voxcraft::params::ids::eqMidFreq, 320.0f);
            deltaParam(voxcraft::params::ids::eqMidGain, -2.0f);
            notes.push_back(isPt ? "Graves e médios-graves limpos" : "Low-end boom cleaned up");
        }

        // Thin / Needs warmth
        if (hit({ "thin", "fin", "magr", "sem corpo", "mais quente", "warm", "quente", "mais grave", "body", "corpo" }))
        {
            setParam(voxcraft::params::ids::toneOn, 1.0f);
            setParam(voxcraft::params::ids::dynamicsOn, 1.0f);
            setParam(voxcraft::params::ids::eqLowCut, std::min(cur(voxcraft::params::ids::eqLowCut), 75.0f));
            deltaParam(voxcraft::params::ids::eqLowGain, 2.5f);
            deltaParam(voxcraft::params::ids::tapeAmount, 18.0f);
            setParam(voxcraft::params::ids::eqCharacter, 5.0f); // Tube
            notes.push_back(isPt ? "Corpo e calor analógico adicionados" : "Low-end warmth and body added");
        }

        // Breaths / Room noise
        if (hit({ "breath", "respira", "ruído", "ruido", "noise", "room", "sala", "fundo" }))
        {
            setParam(voxcraft::params::ids::cleanupOn, 1.0f);
            const float thresh = profile.hasSignal ? std::clamp(profile.noiseFloorDb + 7.0f, -62.0f, -24.0f) : -46.0f;
            setParam(voxcraft::params::ids::gateThreshold, thresh);
            setParam(voxcraft::params::ids::gateAmount, std::max(cur(voxcraft::params::ids::gateAmount), 65.0f));
            setParam(voxcraft::params::ids::gateRelease, 110.0f);
            notes.push_back(isPt ? "Gate ativado para limpar ruído e respirações" : "Gate tightened for breaths & room noise");
        }

        // Brighter / Air / Presence / Cut through
        if (hit({ "bright", "brilho", "air", "ar ", "sparkle", "presence", "presença", "cut through", "cortar", "frente", "clear", "clar" }))
        {
            setParam(voxcraft::params::ids::toneOn, 1.0f);
            setParam(voxcraft::params::ids::dynamicsOn, 1.0f);
            deltaParam(voxcraft::params::ids::eqHighGain, 2.2f);
            deltaParam(voxcraft::params::ids::eqAir, 24.0f);
            deltaParam(voxcraft::params::ids::exciterAmount, 16.0f);
            notes.push_back(isPt ? "Mais brilho, ar e presença" : "Added air, sparkle and presence");
        }

        // Darker
        if (hit({ "darker", "mais escuro", "escuro", "dark", "menos brilho" }))
        {
            setParam(voxcraft::params::ids::toneOn, 1.0f);
            setParam(voxcraft::params::ids::eqHighCut, 13200.0f);
            deltaParam(voxcraft::params::ids::eqHighGain, -2.5f);
            deltaParam(voxcraft::params::ids::eqAir, -20.0f);
            deltaParam(voxcraft::params::ids::reverbTone, -30.0f);
            notes.push_back(isPt ? "Timbre mais escuro e aveludado" : "Darker, smoother vocal tone");
        }

        // Reverb adjustments
        if (hit({ "more reverb", "mais reverb", "big reverb", "reverb grande", "espaço", "espaco", "space", "arena", "wet", "molhad" }))
        {
            setParam(voxcraft::params::ids::spaceOn, 1.0f);
            deltaParam(voxcraft::params::ids::reverbMix, 14.0f);
            if (hit({ "longer", "longo", "giant", "grande", "infinite", "infinito", "arena" }))
                deltaParam(voxcraft::params::ids::reverbTime, 1.4f);
            notes.push_back(isPt ? "Mais reverb no espaço vocal" : "More reverb space added");
        }
        else if (hit({ "less reverb", "menos reverb", "dry", "seco", "sem reverb", "no reverb" }))
        {
            if (hit({ "sem reverb", "no reverb" }))
                setParam(voxcraft::params::ids::reverbMix, 0.0f);
            else
                deltaParam(voxcraft::params::ids::reverbMix, -14.0f);
            notes.push_back(isPt ? "Reverb reduzido para voz mais seca" : "Reverb pulled back for a drier vocal");
        }

        // Delay
        if (hit({ "delay", "echo", "eco", "throw", "slap" }))
        {
            setParam(voxcraft::params::ids::spaceOn, 1.0f);
            if (hit({ "no delay", "sem delay", "menos delay", "less delay" }))
            {
                deltaParam(voxcraft::params::ids::delayMix, -14.0f);
                if (hit({ "no delay", "sem delay" }))
                    setParam(voxcraft::params::ids::delayOn, 0.0f);
            }
            else
            {
                setParam(voxcraft::params::ids::delayOn, 1.0f);
                setParam(voxcraft::params::ids::delayMix, std::max(cur(voxcraft::params::ids::delayMix), 20.0f));
                if (hit({ "slap" }))
                    setParam(voxcraft::params::ids::delaySyncDiv, 11.0f);
                notes.push_back(isPt ? "Delay sincronizado ativado" : "Tempo-synced delay engaged");
            }
        }

        // Hard-tune / Natural tune
        if (hit({ "hard tune", "hard-tune", "autotune", "auto-tune", "robot", "robót", "mais tune" }))
        {
            setParam(voxcraft::params::ids::tuneOn, 1.0f);
            setParam(voxcraft::params::ids::tuneRetuneSpeed, 95.0f);
            notes.push_back(isPt ? "Hard-tune ativado" : "Hard-tuned pitch correction");
        }
        else if (hit({ "natural tune", "natural", "menos tune", "less tune", "subtle tune" }))
        {
            setParam(voxcraft::params::ids::tuneOn, 1.0f);
            setParam(voxcraft::params::ids::tuneRetuneSpeed, 18.0f);
            notes.push_back(isPt ? "Afinação natural e transparente" : "Transparent natural pitch correction");
        }

        // FX: Widener / Phone / Lo-Fi / Chorus / Distortion / Octave
        if (hit({ "wider", "wide", "largo", "larga", "stereo", "estéreo" }))
        {
            setParam(voxcraft::params::ids::fxOn, 1.0f);
            setParam(voxcraft::params::ids::fx1Type, 1.0f); // Widener
            setParam(voxcraft::params::ids::fx1Amount, 48.0f);
            notes.push_back(isPt ? "Widener estéreo aplicado" : "Stereo Widener enabled");
        }
        if (hit({ "phone", "telefone", "rádio", "radio", "megaphone" }))
        {
            setParam(voxcraft::params::ids::fxOn, 1.0f);
            setParam(voxcraft::params::ids::fx1Type, 10.0f); // Phone
            setParam(voxcraft::params::ids::fx1Amount, 88.0f);
            notes.push_back(isPt ? "Efeito Telefone aplicado" : "Phone bandpass effect enabled");
        }
        if (hit({ "lo-fi", "lofi", "wobble", "vhs" }))
        {
            setParam(voxcraft::params::ids::fxOn, 1.0f);
            setParam(voxcraft::params::ids::fx1Type, 9.0f); // Lo-Fi Tape
            setParam(voxcraft::params::ids::fx1Amount, 65.0f);
            notes.push_back(isPt ? "Efeito Lo-Fi Tape ativado" : "Lo-Fi Tape texture enabled");
        }
        if (hit({ "chorus", "coro", "ensemble" }))
        {
            setParam(voxcraft::params::ids::fxOn, 1.0f);
            setParam(voxcraft::params::ids::fx1Type, hit({ "ensemble" }) ? 5.0f : 2.0f);
            setParam(voxcraft::params::ids::fx1Amount, 42.0f);
            notes.push_back(isPt ? "Modulação Chorus/Ensemble ativada" : "Chorus/Ensemble modulation enabled");
        }
        if (hit({ "distor", "drive", "saturat", "grit", "sujo" }))
        {
            setParam(voxcraft::params::ids::fxOn, 1.0f);
            setParam(voxcraft::params::ids::fx1Type, hit({ "distor" }) ? 6.0f : 8.0f); // Distortion or Tube Drive
            setParam(voxcraft::params::ids::fx1Amount, 45.0f);
            notes.push_back(isPt ? "Drive/Distorção vocal ativada" : "Vocal drive/distortion added");
        }
        if (hit({ "octave down", "oitava abaixo", "deep voice", "voz grave", "monster" }))
        {
            setParam(voxcraft::params::ids::tuneOn, 1.0f);
            setParam(voxcraft::params::ids::tuneBendOctave, 0.0f); // -1 Oct
            setParam(voxcraft::params::ids::tuneBendFormant, -3.0f);
            setParam(voxcraft::params::ids::tuneBendMix, 42.0f);
            notes.push_back(isPt ? "Camada de oitava abaixo (-1 Oct) adicionada" : "Added -1 Octave vocal layer");
        }
        else if (hit({ "octave up", "oitava acima", "chipmunk", "high octave" }))
        {
            setParam(voxcraft::params::ids::tuneOn, 1.0f);
            setParam(voxcraft::params::ids::tuneBendOctave, 2.0f); // +1 Oct
            setParam(voxcraft::params::ids::tuneBendFormant, 2.0f);
            setParam(voxcraft::params::ids::tuneBendMix, 38.0f);
            notes.push_back(isPt ? "Camada de oitava acima (+1 Oct) adicionada" : "Added +1 Octave vocal layer");
        }
    }
};

} // namespace voxcraft::ai
