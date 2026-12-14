#include "LocalMixEngine.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace pid = voxcraft::params::ids;

namespace voxcraft::ai
{

namespace
{

struct ArtistSignature
{
    const char* displayName;
    std::vector<const char*> aliases;
    const char* replyPt;
    const char* replyEn;
    std::vector<std::pair<const char*, float>> overrides;
};

juce::String normalizeAscii(const juce::String& input)
{
    juce::String s = juce::String::fromUTF8(input.toRawUTF8()).toLowerCase();
    // Map common Latin/Portuguese/Spanish accented characters to plain ASCII for rock-solid matching
    static const std::array<std::pair<const char*, const char*>, 30> reps {{
        { "\xc3\xa1", "a" }, { "\xc3\xa0", "a" }, { "\xc3\xa2", "a" }, { "\xc3\xa3", "a" }, { "\xc3\xa4", "a" },
        { "\xc3\xa9", "e" }, { "\xc3\xa8", "e" }, { "\xc3\xaa", "e" }, { "\xc3\xab", "e" },
        { "\xc3\xad", "i" }, { "\xc3\xac", "i" }, { "\xc3\xae", "i" }, { "\xc3\xaf", "i" },
        { "\xc3\xb3", "o" }, { "\xc3\xb2", "o" }, { "\xc3\xb4", "o" }, { "\xc3\xb5", "o" }, { "\xc3\xb6", "o" },
        { "\xc3\xba", "u" }, { "\xc3\xb9", "u" }, { "\xc3\xbb", "u" }, { "\xc3\xbc", "u" },
        { "\xc3\xa7", "c" }, { "\xc3\xb1", "n" }, { "\xc4\x93", "e" }, { "\xc5\x8d", "o" },
        { "\xe2\x80\x99", "'" }, { "\xe2\x80\x98", "'" }, { "\xe2\x80\x9c", "\"" }, { "\xe2\x80\x9d", "\"" }
    }};
    for (const auto& r : reps)
        s = s.replace(juce::String::fromUTF8(r.first), r.second);
    return s;
}

bool isWordChar(juce::juce_wchar c) noexcept
{
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '#';
}

bool matchTokenOrPhrase(const juce::String& hay, const char* needleC)
{
    const juce::String needle = normalizeAscii(needleC).trim();
    if (needle.isEmpty())
        return false;

    int start = 0;
    while (true)
    {
        const int idx = hay.indexOf(start, needle);
        if (idx < 0)
            return false;

        const bool leftOk  = (idx == 0) || ! isWordChar(hay[idx - 1]);
        const int  endIdx  = idx + needle.length();
        const bool rightOk = (endIdx >= hay.length()) || ! isWordChar(hay[endIdx]);

        if (leftOk && rightOk)
            return true;

        start = idx + 1;
    }
}

bool hitAny(const juce::String& hay, std::initializer_list<const char*> terms)
{
    for (const char* t : terms)
        if (matchTokenOrPhrase(hay, t))
            return true;
    return false;
}

bool detectPortuguese(const juce::String& norm)
{
    return hitAny(norm, {
        "quero", "estilo", "voz", "vocal", "vocais", "mais", "menos", "com", "sem",
        "menor", "maior", "ouvido", "esquerdo", "direito", "lado", "afinacao", "afinar",
        "brilho", "agudos", "graves", "sibilancia", "respiracao", "eco", "efeito",
        "telefone", "fundo", "harmonia", "coro", "mistura", "tira", "mete", "coloca",
        "pouco", "muito", "limpo", "agressivo", "suave", "analise", "analisa"
    });
}

void resetToCleanTemplate(const std::function<void(const char*, float)>& setP)
{
    setP(pid::masterBypass, 0.0f);
    setP(pid::globalPan, 0.0f);
    setP(pid::inputGain, 0.0f);
    setP(pid::outputGain, 0.0f);
    setP(pid::globalMix, 100.0f);

    setP(pid::tuneOn, 1.0f);
    setP(pid::tuneRetuneSpeed, 28.0f);
    setP(pid::tuneHumanize, 48.0f);
    setP(pid::tuneFlexTune, 35.0f);
    setP(pid::tuneVibrato, 65.0f);
    setP(pid::tuneAmount, 85.0f);
    setP(pid::tuneFormant, 0.0f);
    setP(pid::tuneDetune, 0.0f);
    setP(pid::tuneVoiceType, 0.0f);
    setP(pid::tuneNoteMask, 4095.0f);
    setP(pid::tuneBendOctave, 1.0f);
    setP(pid::tuneBendFormant, 0.0f);
    setP(pid::tuneBendMix, 0.0f);

    setP(pid::cleanupOn, 1.0f);
    setP(pid::deesserAmount, 30.0f);
    setP(pid::deesserFocus, 6800.0f);
    setP(pid::gateThreshold, -58.0f);
    setP(pid::gateAmount, 32.0f);
    setP(pid::gateRelease, 130.0f);

    setP(pid::toneOn, 1.0f);
    setP(pid::eqCharacter, 0.0f);
    setP(pid::eqLowCut, 88.0f);
    setP(pid::eqHighCut, 18500.0f);
    setP(pid::eqLowGain, 0.0f);
    setP(pid::eqMidFreq, 1400.0f);
    setP(pid::eqMidGain, 0.0f);
    setP(pid::eqMidQ, 1.2f);
    setP(pid::eqHighGain, 1.4f);
    setP(pid::eqAir, 18.0f);

    setP(pid::dynamicsOn, 1.0f);
    setP(pid::compCharacter, 0.0f);
    setP(pid::compAmount, 44.0f);
    setP(pid::glueAmount, 24.0f);
    setP(pid::tapeAmount, 16.0f);
    setP(pid::exciterAmount, 16.0f);

    setP(pid::spaceOn, 1.0f);
    setP(pid::reverbType, 1.0f);
    setP(pid::reverbMix, 16.0f);
    setP(pid::reverbTime, 1.5f);
    setP(pid::reverbTone, 0.0f);
    setP(pid::delayOn, 0.0f);
    setP(pid::delaySyncDiv, 3.0f);
    setP(pid::delayMix, 12.0f);
    setP(pid::delayFeedback, 24.0f);
    setP(pid::delayTone, -18.0f);
    setP(pid::spaceDuck, 48.0f);

    setP(pid::fxOn, 0.0f);
    setP(pid::fx1Type, 0.0f);
    setP(pid::fx1Amount, 0.0f);
    setP(pid::fx1PostSpace, 0.0f);
    setP(pid::fx2Type, 0.0f);
    setP(pid::fx2Amount, 0.0f);
    setP(pid::fx2PostSpace, 0.0f);
}

const std::vector<ArtistSignature>& getArtistDatabase()
{
    static const std::vector<ArtistSignature> db = {
        // ================= XXXTENTACION (3 DISTINCT ERAS) =================
        {
            "XXXTENTACION (2016 Raw)",
            { "xxxtentacion 2015", "xxxtentacion 2016", "x 2016", "xxx 2016", "era 2016", "look at me", "yung bratz", "take a step back", "xxxtentacion raw", "xxxtentacion agressivo", "xxxtentacion screamo", "x raw" },
            "Cadeia XXXTENTACION Era 2016 (SoundCloud raw, FET agressivo, médios 2.4kHz rasgados e overdrive).",
            "XXXTENTACION 2016 Raw era: aggressive FET bite, 2.4 kHz push, gritty Distortion and dry punch.",
            {
                { pid::tuneOn, 0.0f }, { pid::tuneRetuneSpeed, 8.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 22.0f }, { pid::gateThreshold, -54.0f },
                { pid::eqCharacter, 7.0f }, { pid::eqLowCut, 112.0f }, { pid::eqLowGain, -1.5f },
                { pid::eqMidFreq, 2400.0f }, { pid::eqMidGain, 3.4f }, { pid::eqMidQ, 1.1f },
                { pid::eqHighGain, 1.2f }, { pid::eqAir, 8.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 76.0f }, { pid::glueAmount, 36.0f },
                { pid::tapeAmount, 42.0f }, { pid::exciterAmount, 24.0f },
                { pid::reverbType, 4.0f }, { pid::reverbMix, 10.0f }, { pid::reverbTime, 0.8f }, { pid::reverbTone, -26.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 6.0f }, { pid::fx1Amount, 46.0f }
            }
        },
        {
            "XXXTENTACION (2017 '17')",
            { "xxxtentacion 2017", "x 2017", "xxx 2017", "era 2017", "album 17", "17 era", "jocelyn flores", "revenge", "everybody dies in their nightmares", "xxxtentacion sad", "xxxtentacion acustico", "xxxtentacion lofi", "x 17" },
            "Cadeia XXXTENTACION 2017 ('17'): voz íntima acústica lo-fi, calor Tube, agudos suaves, Vintage reverb e fita analógica.",
            "XXXTENTACION 2017 ('17' era): intimate lo-fi bedroom acoustic warmth, Tube color, rolled-off highs and Vintage space.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 18.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 25.0f }, { pid::gateThreshold, -64.0f }, { pid::gateAmount, 20.0f },
                { pid::eqCharacter, 5.0f }, { pid::eqLowCut, 78.0f }, { pid::eqHighCut, 13400.0f },
                { pid::eqLowGain, 2.2f }, { pid::eqMidFreq, 520.0f }, { pid::eqMidGain, 0.8f }, { pid::eqHighGain, -1.0f }, { pid::eqAir, 10.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 42.0f }, { pid::glueAmount, 28.0f },
                { pid::tapeAmount, 36.0f }, { pid::exciterAmount, 8.0f },
                { pid::reverbType, 11.0f }, { pid::reverbMix, 21.0f }, { pid::reverbTime, 1.85f }, { pid::reverbTone, -34.0f },
                { pid::spaceDuck, 40.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 9.0f }, { pid::fx1Amount, 22.0f },
                { pid::fx2Type, 1.0f }, { pid::fx2Amount, 14.0f }
            }
        },
        {
            "XXXTENTACION (2018 '?')",
            { "xxxtentacion 2018", "x 2018", "xxx 2018", "era 2018", "album ?", "xxxtentacion melodic", "sad!", "moonlight", "skins", "numb", "whoa", "xxxtentacion", "xxx tentacion" },
            "Cadeia XXXTENTACION 2018 ('?'): emo-trap melódico polido, Punch rápido, Dark Hall controlado, delay 1/4 com ducking e tune 64%.",
            "XXXTENTACION 2018 ('?' era): polished melodic emo-trap, Punch compression, Dark Hall, ducked 1/4 delay and 64% tune.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 64.0f },
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, {pid::tuneAmount, 90.0f},
                { pid::deesserAmount, 34.0f }, { pid::gateThreshold, -56.0f }, { pid::gateAmount, 36.0f },
                { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 92.0f }, { pid::eqHighCut, 17800.0f },
                { pid::eqLowGain, -0.8f }, { pid::eqMidFreq, 2850.0f }, { pid::eqMidGain, 2.0f }, { pid::eqHighGain, 2.2f }, { pid::eqAir, 26.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 56.0f }, { pid::glueAmount, 30.0f },
                { pid::tapeAmount, 20.0f }, { pid::exciterAmount, 20.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 20.0f }, { pid::reverbTime, 2.1f }, { pid::reverbTone, -18.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 13.0f }, { pid::delayFeedback, 26.0f }, { pid::delayTone, -24.0f },
                { pid::spaceDuck, 56.0f }, { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 22.0f }
            }
        },

        // ================= REQUESTED ARTISTS: CHRIS GREY, ALEX WARREN, FAOUZIA =================
        {
            "Chris Grey",
            { "chris grey", "chis grey", "chris gray", "let the world burn", "make the angels cry", "haunted" },
            "Cadeia Chris Grey: alt-R&B sombrio e cinematográfico, Silk suave, calor de fita, Dark Hall envolvente e Chorus subtil.",
            "Chris Grey dark alt-R&B: velvety Silk compression, warm tape sheen, moody Dark Hall + subtle Chorus & 1/8D echo.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 52.0f },
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, {pid::tuneAmount, 84.0f},
                { pid::deesserAmount, 36.0f }, { pid::deesserFocus, 6900.0f },
                { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 84.0f }, { pid::eqHighCut, 15800.0f },
                { pid::eqLowGain, 1.2f }, { pid::eqMidFreq, 420.0f }, { pid::eqMidGain, -1.2f }, { pid::eqHighGain, 1.5f }, { pid::eqAir, 24.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 52.0f }, { pid::glueAmount, 34.0f },
                { pid::tapeAmount, 28.0f }, { pid::exciterAmount, 16.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 25.0f }, { pid::reverbTime, 2.7f }, { pid::reverbTone, -30.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 7.0f }, { pid::delayMix, 14.0f }, { pid::delayFeedback, 30.0f }, { pid::delayTone, -35.0f },
                { pid::spaceDuck, 60.0f }, { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 18.0f }, { pid::fx2Type, 1.0f }, { pid::fx2Amount, 20.0f }
            }
        },
        {
            "Alex Warren",
            { "alex warren", "ordinary", "carry you home", "before you leave me" },
            "Cadeia Alex Warren: pop-balada emocional, corpo quente e aberto, Smooth + Glue limpos, Clear Hall e afinação natural.",
            "Alex Warren emotional pop-anthem: warm natural body, Smooth + Glue leveling, Clear Hall and expressive pitch polish.",
            {
                { pid::tuneScale, 1.0f }, { pid::tuneRetuneSpeed, 28.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 32.0f },
                { pid::eqCharacter, 0.0f }, { pid::eqLowCut, 85.0f }, { pid::eqHighCut, 18800.0f },
                { pid::eqLowGain, 0.9f }, { pid::eqMidFreq, 1800.0f }, { pid::eqMidGain, 1.4f }, { pid::eqHighGain, 2.1f }, { pid::eqAir, 28.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 48.0f }, { pid::glueAmount, 36.0f },
                { pid::tapeAmount, 18.0f }, { pid::exciterAmount, 20.0f },
                { pid::reverbType, 9.0f }, { pid::reverbMix, 22.0f }, { pid::reverbTime, 2.3f }, { pid::reverbTone, -5.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 11.0f }, { pid::delayFeedback, 22.0f },
                { pid::spaceDuck, 58.0f }, { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 18.0f }
            }
        },
        {
            "Faouzia",
            { "faouzia", "tears of gold", "minefields", "rip love", "you dont even know me" },
            "Cadeia Faouzia: voz pop poderosa cinematográfica, EQ Clarity cirúrgico, Silk + Glue controlados, Bright Hall amplo e ar sedoso.",
            "Faouzia powerhouse pop: Clarity presence, Silk + Glue dynamic control, sparkling Bright Hall and natural vibrato-safe tuning.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 22.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 42.0f }, { pid::deesserFocus, 7200.0f },
                { pid::eqCharacter, 2.0f }, { pid::eqLowCut, 105.0f }, { pid::eqLowGain, -1.2f },
                { pid::eqMidFreq, 2600.0f }, { pid::eqMidGain, 1.8f }, { pid::eqHighGain, 2.5f }, { pid::eqAir, 36.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 52.0f }, { pid::glueAmount, 40.0f },
                { pid::tapeAmount, 14.0f }, { pid::exciterAmount, 22.0f },
                { pid::reverbType, 7.0f }, { pid::reverbMix, 23.0f }, { pid::reverbTime, 2.5f }, { pid::reverbTone, 12.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 12.0f }, { pid::delayFeedback, 25.0f }, { pid::delayTone, -10.0f },
                { pid::spaceDuck, 62.0f }, { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 22.0f }
            }
        },

        // ================= MALE INTERNATIONAL ARTISTS =================
        {
            "Don Toliver",
            { "don toliver", "heaven or hell", "lovesick", "after party", "no idea", "hardstone" },
            "Cadeia Don Toliver: autotune forte e suave, graves controlados, Dark Hall profundo, eco 1/4 com ducking e Chorus espacial.",
            "Don Toliver spacey melodic trap: crisp 82% tuning, Dense + Silk compression, Dark Hall, ducked 1/4 delay & Chorus width.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 82.0f },
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, {pid::tuneAmount, 96.0f},
                { pid::deesserAmount, 38.0f }, { pid::gateThreshold, -55.0f }, { pid::gateAmount, 42.0f },
                { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 96.0f }, { pid::eqLowGain, -1.2f },
                { pid::eqMidFreq, 1900.0f }, { pid::eqMidGain, 1.6f }, { pid::eqHighGain, 2.2f }, { pid::eqAir, 30.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 62.0f }, { pid::glueAmount, 36.0f },
                { pid::tapeAmount, 22.0f }, { pid::exciterAmount, 20.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 26.0f }, { pid::reverbTime, 2.8f }, { pid::reverbTone, -20.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 15.0f }, { pid::delayFeedback, 32.0f }, { pid::delayTone, -28.0f },
                { pid::spaceDuck, 65.0f }, { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 18.0f }, { pid::fx2Type, 1.0f }, { pid::fx2Amount, 22.0f }
            }
        },
        {
            "Travis Scott",
            { "travis scott", "astroworld", "utopia", "rodeo", "sicko mode", "goosebumps", "fein" },
            "Cadeia Travis Scott: hard-tune agressivo, compressão FET incisiva, Hall espacial escuro, delay 1/8D e textura psicadélica.",
            "Travis Scott psychedelic trap: hard-tune lock, aggressive FET punch, deep Dark Hall, 1/8D echo and Wobble texture.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 90.0f },
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, {pid::tuneAmount, 96.0f},
                { pid::deesserAmount, 40.0f }, { pid::gateThreshold, -54.0f }, { pid::gateAmount, 45.0f },
                { pid::eqCharacter, 7.0f }, { pid::eqLowCut, 102.0f }, { pid::eqLowGain, -1.8f },
                { pid::eqMidFreq, 2400.0f }, { pid::eqMidGain, 2.2f }, { pid::eqHighGain, 2.4f }, { pid::eqAir, 28.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 68.0f }, { pid::glueAmount, 40.0f },
                { pid::tapeAmount, 26.0f }, { pid::exciterAmount, 24.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 27.0f }, { pid::reverbTime, 3.1f }, { pid::reverbTone, -26.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 7.0f }, { pid::delayMix, 16.0f }, { pid::delayFeedback, 34.0f }, { pid::delayTone, -32.0f },
                { pid::spaceDuck, 68.0f }, { pid::fxOn, 1.0f }, { pid::fx1Type, 3.0f }, { pid::fx1Amount, 12.0f }, { pid::fx2Type, 1.0f }, { pid::fx2Amount, 25.0f }
            }
        },
        {
            "Drake",
            { "drake", "ovo", "40 style", "marvins room", "take care", "her loss", "for all the dogs" },
            "Cadeia Drake (estilo OVO / 40): médio-graves encorpados, corte de agudos a 13.8kHz, calor de fita, Chamber escuro e eco filtrado.",
            "Drake OVO warm dark chain: smooth body warmth, 13.8 kHz top roll-off, rich Tape saturation and filtered Chamber.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 62.0f },
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, {pid::tuneAmount, 90.0f},
                { pid::deesserAmount, 36.0f },
                { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 82.0f }, { pid::eqHighCut, 13800.0f },
                { pid::eqLowGain, 1.4f }, { pid::eqMidFreq, 1350.0f }, { pid::eqMidGain, 1.1f }, { pid::eqHighGain, -0.5f }, { pid::eqAir, 12.0f },
                { pid::compCharacter, 3.0f }, { pid::compAmount, 54.0f }, { pid::glueAmount, 34.0f },
                { pid::tapeAmount, 30.0f }, { pid::exciterAmount, 10.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 21.0f }, { pid::reverbTime, 2.2f }, { pid::reverbTone, -38.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 13.0f }, { pid::delayFeedback, 28.0f }, { pid::delayTone, -45.0f },
                { pid::spaceDuck, 62.0f }, { pid::fxOn, 1.0f }, { pid::fx1Type, 7.0f }, { pid::fx1Amount, 18.0f }
            }
        },
        {
            "The Weeknd",
            { "the weeknd", "weeknd", "blinding lights", "after hours", "starboy", "abel" },
            "Cadeia The Weeknd: brilho pop oitentista, Plate luminoso, Chorus espacial subtil e presença cristalina.",
            "The Weeknd pop-synth gloss: Uptown clarity, airy 34% sparkle, Silk/Punch control, Plate + Chorus shimmer.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 46.0f },
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, {pid::tuneAmount, 84.0f},
                { pid::deesserAmount, 38.0f }, { pid::deesserFocus, 7400.0f },
                { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 95.0f }, { pid::eqLowGain, -1.0f },
                { pid::eqMidFreq, 2400.0f }, { pid::eqMidGain, 1.4f }, { pid::eqHighGain, 2.4f }, { pid::eqAir, 34.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 52.0f }, { pid::glueAmount, 34.0f },
                { pid::tapeAmount, 22.0f }, { pid::exciterAmount, 22.0f },
                { pid::reverbType, 5.0f }, { pid::reverbMix, 24.0f }, { pid::reverbTime, 2.4f }, { pid::reverbTone, 8.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 6.0f }, { pid::delayMix, 14.0f }, { pid::delayFeedback, 28.0f },
                { pid::spaceDuck, 58.0f }, { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 16.0f }, { pid::fx2Type, 1.0f }, { pid::fx2Amount, 20.0f }
            }
        },
        {
            "Post Malone",
            { "post malone", "posty", "sunflower", "circles", "rockstar" },
            "Cadeia Post Malone: vibrato natural com compressão quente, Chorus largo, Plate moderno e brilho equilibrado.",
            "Post Malone melodic pop-trap: natural-fast tune, Warm + Glue thickness, lush Plate and Chorus spread.",
            {
                { pid::tuneScale, 1.0f }, { pid::tuneRetuneSpeed, 58.0f },
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, {pid::tuneAmount, 90.0f},
                { pid::deesserAmount, 34.0f },
                { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 92.0f }, { pid::eqLowGain, 0.8f },
                { pid::eqMidFreq, 1850.0f }, { pid::eqMidGain, 1.5f }, { pid::eqHighGain, 2.0f }, { pid::eqAir, 26.0f },
                { pid::compCharacter, 3.0f }, { pid::compAmount, 54.0f }, { pid::glueAmount, 32.0f },
                { pid::tapeAmount, 24.0f }, { pid::exciterAmount, 18.0f },
                { pid::reverbType, 5.0f }, { pid::reverbMix, 23.0f }, { pid::reverbTime, 2.2f }, { pid::reverbTone, -8.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 13.0f }, { pid::delayFeedback, 26.0f },
                { pid::spaceDuck, 56.0f }, { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 20.0f }
            }
        },
        {
            "Frank Ocean",
            { "frank ocean", "blonde", "channel orange", "nights", "ivy" },
            "Cadeia Frank Ocean: intimidade analógica Tube, Room curto orgânico, tape saturation e afinação ultra natural.",
            "Frank Ocean Blonde aesthetic: organic Tube intimacy, Tape warmth, short cozy Room and ultra-natural pitch.",
            {
                { pid::tuneRetuneSpeed, 16.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 28.0f },
                { pid::eqCharacter, 5.0f }, { pid::eqLowCut, 76.0f }, { pid::eqHighCut, 15200.0f },
                { pid::eqLowGain, 1.6f }, { pid::eqMidFreq, 950.0f }, { pid::eqMidGain, 0.8f }, { pid::eqHighGain, 0.8f }, { pid::eqAir, 14.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 40.0f }, { pid::glueAmount, 28.0f },
                { pid::tapeAmount, 32.0f }, { pid::exciterAmount, 10.0f },
                { pid::reverbType, 4.0f }, { pid::reverbMix, 14.0f }, { pid::reverbTime, 1.1f }, { pid::reverbTone, -24.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 7.0f }, { pid::fx1Amount, 20.0f }
            }
        },
        {
            "Bryson Tiller",
            { "bryson tiller", "trapsoul", "dont", "exchange" },
            "Cadeia Bryson Tiller (TrapSoul): graves aconchegantes, Dark Hall filtrado, Tape 28% e tune médio-rápido.",
            "Bryson Tiller TrapSoul: warm low-mid pillow, smooth high roll-off, Silk compression and moody Dark Hall.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 66.0f },
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, {pid::tuneAmount, 90.0f},
                { pid::deesserAmount, 34.0f },
                { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 84.0f }, { pid::eqHighCut, 14600.0f },
                { pid::eqLowGain, 1.5f }, { pid::eqHighGain, 0.6f }, { pid::eqAir, 16.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 52.0f }, { pid::glueAmount, 32.0f },
                { pid::tapeAmount, 28.0f }, { pid::exciterAmount, 12.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 23.0f }, { pid::reverbTime, 2.4f }, { pid::reverbTone, -34.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 7.0f }, { pid::delayMix, 14.0f }, { pid::delayFeedback, 28.0f }, { pid::delayTone, -40.0f },
                { pid::spaceDuck, 62.0f }
            }
        },
        {
            "Brent Faiyaz",
            { "brent faiyaz", "sonder", "wasteland", "all mine", "dead man walking" },
            "Cadeia Brent Faiyaz: R&B vintage quente, Room aconchegante, compressão Smooth e textura analógica sem excesso de brilho.",
            "Brent Faiyaz vintage alt-R&B: smoky Classic tone, smooth optical Glue, intimate Room and analog warmth.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 26.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 30.0f },
                { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 78.0f }, { pid::eqHighCut, 14800.0f },
                { pid::eqLowGain, 1.8f }, { pid::eqHighGain, 0.4f }, { pid::eqAir, 12.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 46.0f }, { pid::glueAmount, 32.0f },
                { pid::tapeAmount, 34.0f }, { pid::exciterAmount, 10.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 19.0f }, { pid::reverbTime, 1.7f }, { pid::reverbTone, -28.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 7.0f }, { pid::fx1Amount, 24.0f }
            }
        },
        {
            "Giveon",
            { "giveon", "heartbreak anniversary", "for tonight" },
            "Cadeia Giveon: foco rico em voz barítono grave, calor Classic, Short Plate limpo e afinação transparente.",
            "Giveon deep baritone R&B: low-cut at 68 Hz to preserve rich chest resonance, Warm compression and velvety Plate.",
            {
                { pid::tuneRetuneSpeed, 20.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 28.0f },
                { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 68.0f }, { pid::eqLowGain, 2.2f },
                { pid::eqMidFreq, 2100.0f }, { pid::eqMidGain, 1.2f }, { pid::eqHighGain, 1.4f }, { pid::eqAir, 20.0f },
                { pid::compCharacter, 3.0f }, { pid::compAmount, 46.0f }, { pid::glueAmount, 34.0f }, { pid::tapeAmount, 24.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 19.0f }, { pid::reverbTime, 1.8f }, { pid::reverbTone, -16.0f }
            }
        },
        {
            "PARTYNEXTDOOR",
            { "partynextdoor", "pnd", "recognize", "come and see me" },
            "Cadeia PARTYNEXTDOOR: R&B noturno subaquático, corte agudo suave, Chorus + Dark Hall e autotune cremoso.",
            "PARTYNEXTDOOR moody nocturnal R&B: smooth high roll-off, rich Chorus spread, Dark Hall and 74% melodic tune.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 74.0f },
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, {pid::tuneAmount, 90.0f},
                { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 84.0f }, { pid::eqHighCut, 13200.0f },
                { pid::eqLowGain, 1.6f }, { pid::eqHighGain, -0.6f }, { pid::eqAir, 10.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 54.0f }, { pid::tapeAmount, 30.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 27.0f }, { pid::reverbTime, 2.9f }, { pid::reverbTone, -42.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 15.0f }, { pid::delayTone, -42.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 24.0f }
            }
        },
        {
            "Nav",
            { "nav", "myself", "turks", "tap" },
            "Cadeia Nav: hard-tune robótico limpo, médios Clarity presentes, reverb curto nítido e zero lama.",
            "Nav clean melodic rap: tight 92% retune, crisp Clarity mids, Punch compression and focused digital reflection.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 92.0f },
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, {pid::tuneAmount, 96.0f},
                { pid::eqCharacter, 2.0f }, { pid::eqLowCut, 108.0f }, { pid::eqLowGain, -1.6f },
                { pid::eqMidFreq, 2500.0f }, { pid::eqMidGain, 2.0f }, { pid::eqHighGain, 2.2f }, { pid::eqAir, 24.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 58.0f }, { pid::glueAmount, 30.0f },
                { pid::reverbType, 3.0f }, { pid::reverbMix, 18.0f }, { pid::reverbTime, 1.6f }, { pid::reverbTone, -8.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 12.0f }
            }
        },
        {
            "Playboi Carti",
            { "playboi carti", "carti", "wlr", "whole lotta red", "magnolia", "sky", "opium" },
            "Cadeia Playboi Carti: hard-tune 98%, camada subtil +1 Oct / formante, FET punch agressivo, brilho agudo e Tube Drive.",
            "Playboi Carti Rage/Opium: 98% hard-tune, subtle +1 Oct energy layer, FET slam and Tube Drive bite.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 98.0f },
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, {pid::tuneAmount, 96.0f},
                { pid::tuneBendOctave, 2.0f }, { pid::tuneBendFormant, 2.0f }, { pid::tuneBendMix, 16.0f },
                { pid::deesserAmount, 36.0f }, { pid::gateThreshold, -52.0f }, { pid::gateAmount, 46.0f },
                { pid::eqCharacter, 7.0f }, { pid::eqLowCut, 120.0f }, { pid::eqLowGain, -2.2f },
                { pid::eqMidFreq, 3100.0f }, { pid::eqMidGain, 2.8f }, { pid::eqHighGain, 2.8f }, { pid::eqAir, 32.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 70.0f }, { pid::glueAmount, 36.0f }, { pid::exciterAmount, 28.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 15.0f }, { pid::reverbTime, 1.4f }, { pid::reverbTone, -12.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 8.0f }, { pid::fx1Amount, 26.0f }, { pid::fx2Type, 1.0f }, { pid::fx2Amount, 22.0f }
            }
        },
        {
            "Yeat",
            { "yeat", "monëy so big", "money so big", "2093", "flawless", "up 2 me" },
            "Cadeia Yeat: hard-tune pesado, sub-oitava sutil para peso, compressão Dense firme e Tube Drive moderno.",
            "Yeat Rage/Tonka vocal: 96% tune, subtle -1 Oct weight layer, Dense compression and crisp Tube Drive sheen.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 96.0f },
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, {pid::tuneAmount, 96.0f},
                { pid::tuneBendOctave, 0.0f }, { pid::tuneBendFormant, -1.5f }, { pid::tuneBendMix, 14.0f },
                { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 108.0f }, { pid::eqLowGain, -1.5f },
                { pid::eqMidFreq, 2600.0f }, { pid::eqMidGain, 2.2f }, { pid::eqHighGain, 2.5f }, { pid::eqAir, 26.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 68.0f }, { pid::glueAmount, 38.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 18.0f }, { pid::reverbTime, 1.9f }, { pid::reverbTone, -20.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 6.0f }, { pid::delayMix, 12.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 8.0f }, { pid::fx1Amount, 24.0f }, { pid::fx2Type, 1.0f }, { pid::fx2Amount, 26.0f }
            }
        },
        {
            "Juice WRLD",
            { "juice wrld", "lucid dreams", "all girls are the same", "robbery", "goodbye and good riddance" },
            "Cadeia Juice WRLD: emo-rap melódico na cara, tune rápido expressivo, EQ Modern brilhante e Hall atmosférico.",
            "Juice WRLD emo-melodic rap: forward Modern presence, 78% expressive tune, Punch comp and spacious Hall + 1/4 delay.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 78.0f },
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, {pid::tuneAmount, 96.0f},
                { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 96.0f }, { pid::eqLowGain, -1.0f },
                { pid::eqMidFreq, 2700.0f }, { pid::eqMidGain, 2.1f }, { pid::eqHighGain, 2.4f }, { pid::eqAir, 30.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 60.0f }, { pid::glueAmount, 34.0f }, { pid::exciterAmount, 22.0f },
                { pid::reverbType, 9.0f }, { pid::reverbMix, 23.0f }, { pid::reverbTime, 2.4f }, { pid::reverbTone, -10.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 14.0f }, { pid::delayFeedback, 28.0f }
            }
        },
        {
            "Lil Peep",
            { "lil peep", "star shopping", "awful things", "save that shit", "emo rap" },
            "Cadeia Lil Peep: estética lo-fi emo com Chorus largo, Tape quente, Short Plate e presença média crua.",
            "Lil Peep emo-goth chorus stack: Analog Warmth, rich stereo Chorus + Ensemble feel, and gritty intimate mids.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 42.0f },
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, {pid::tuneAmount, 84.0f},
                { pid::eqCharacter, 5.0f }, { pid::eqLowCut, 88.0f }, { pid::eqHighCut, 15200.0f },
                { pid::eqLowGain, 1.0f }, { pid::eqMidFreq, 1900.0f }, { pid::eqMidGain, 1.8f }, { pid::eqHighGain, 1.0f }, { pid::eqAir, 14.0f },
                { pid::compCharacter, 3.0f }, { pid::compAmount, 56.0f }, { pid::tapeAmount, 32.0f },
                { pid::reverbType, 5.0f }, { pid::reverbMix, 24.0f }, { pid::reverbTime, 2.1f }, { pid::reverbTone, -22.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 34.0f }, { pid::fx2Type, 9.0f }, { pid::fx2Amount, 16.0f }
            }
        },
        {
            "Future",
            { "future", "pluto", "mask off", "march madness", "ds2" },
            "Cadeia Future: graves limpos, tune firme a 88%, FET denso, Dark Hall e eco 1/4 com ducking.",
            "Future trap vocal: crisp low-mid cut, 88% hard-tune, Dense/FET lock and moody Dark Hall.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 88.0f },
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, {pid::tuneAmount, 96.0f},
                { pid::eqCharacter, 4.0f }, { pid::eqLowCut, 108.0f }, { pid::eqLowGain, -1.6f },
                { pid::eqMidFreq, 2400.0f }, { pid::eqMidGain, 2.0f }, { pid::eqHighGain, 2.1f }, { pid::eqAir, 24.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 66.0f }, { pid::glueAmount, 38.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 20.0f }, { pid::reverbTime, 2.1f }, { pid::reverbTone, -20.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 13.0f }, { pid::delayFeedback, 28.0f }
            }
        },
        {
            "Lil Baby",
            { "lil baby", "drip too hard", "my turn", "freestyle" },
            "Cadeia Lil Baby: presença rápida na frente da batida, compressão Punch firme, brilho direto e Short Plate curto.",
            "Lil Baby tight Atlanta trap: 84% snappy tune, Punch + Dense control, forward 3kHz bite and Short Plate.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 84.0f },
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, {pid::tuneAmount, 96.0f},
                { pid::eqCharacter, 2.0f }, { pid::eqLowCut, 110.0f }, { pid::eqLowGain, -1.8f },
                { pid::eqMidFreq, 3000.0f }, { pid::eqMidGain, 2.3f }, { pid::eqHighGain, 2.4f }, { pid::eqAir, 26.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 66.0f }, { pid::glueAmount, 36.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 14.0f }, { pid::reverbTime, 1.2f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 6.0f }, { pid::delayMix, 10.0f }
            }
        },
        {
            "Gunna",
            { "gunna", "fukumean", "drip or drown", "wunna" },
            "Cadeia Gunna: fluxo suave sedoso, tune 82% limpo, Silk + Tape para arredondar agudos e Dark Hall curto.",
            "Gunna smooth pocket trap: silky 82% tune, controlled 7kHz de-esser, Silk comp and velvet Room/Hall.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 82.0f },
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, {pid::tuneAmount, 96.0f},
                { pid::deesserAmount, 42.0f },
                { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 96.0f }, { pid::eqLowGain, -0.8f },
                { pid::eqHighGain, 1.8f }, { pid::eqAir, 22.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 58.0f }, { pid::glueAmount, 34.0f }, { pid::tapeAmount, 24.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 18.0f }, { pid::reverbTime, 1.8f }, { pid::reverbTone, -22.0f }
            }
        },
        {
            "21 Savage",
            { "21 savage", "a lot", "redrum", "savage mode" },
            "Cadeia 21 Savage: rap seco e grave na cara, quase sem reverb, FET sólido e zero excesso de afinação.",
            "21 Savage dry menacing rap: dry Ambiance, gritty Contour mids, tight FET compression and minimal tune.",
            {
                { pid::tuneOn, 0.0f }, { pid::tuneRetuneSpeed, 10.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::eqCharacter, 7.0f }, { pid::eqLowCut, 90.0f }, { pid::eqLowGain, 0.6f },
                { pid::eqMidFreq, 2000.0f }, { pid::eqMidGain, 1.6f }, { pid::eqHighGain, 1.5f }, { pid::eqAir, 12.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 68.0f }, { pid::glueAmount, 40.0f }, { pid::tapeAmount, 22.0f },
                { pid::reverbType, 12.0f }, { pid::reverbMix, 8.0f }, { pid::reverbTime, 0.7f }, { pid::reverbTone, -25.0f }
            }
        },
        {
            "Kendrick Lamar",
            { "kendrick lamar", "kendrick", "kdot", "gnx", "damn", "humble", "not like us" },
            "Cadeia Kendrick Lamar: dicção ultra-nítida Clarity, compressão Punch + FET precisa e sala seca profissional.",
            "Kendrick Lamar surgical rap lead: crisp Clarity articulation, Punch compression, tape density and dry Room focus.",
            {
                { pid::tuneOn, 0.0f }, { pid::tuneRetuneSpeed, 6.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 38.0f }, { pid::gateThreshold, -56.0f }, { pid::gateAmount, 40.0f },
                { pid::eqCharacter, 2.0f }, { pid::eqLowCut, 98.0f }, { pid::eqLowGain, -1.2f },
                { pid::eqMidFreq, 2600.0f }, { pid::eqMidGain, 2.0f }, { pid::eqHighGain, 2.1f }, { pid::eqAir, 22.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 64.0f }, { pid::glueAmount, 36.0f }, { pid::tapeAmount, 20.0f },
                { pid::reverbType, 4.0f }, { pid::reverbMix, 9.0f }, { pid::reverbTime, 0.85f }
            }
        },
        {
            "Eminem",
            { "eminem", "slim shady", "marshall mathers", "lose yourself", "rap god" },
            "Cadeia Eminem: ataque FET ultrarrápido para sílabas rápidas, presença 3.4kHz cortante, Room apertado e Slapback sutil.",
            "Eminem fast-rap articulation: 0.6ms FET snap, sharp 3.4kHz presence, double/slapback depth and tight Room.",
            {
                { pid::tuneOn, 0.0f },
                { pid::deesserAmount, 44.0f }, { pid::deesserFocus, 7400.0f },
                { pid::eqCharacter, 2.0f }, { pid::eqLowCut, 110.0f }, { pid::eqLowGain, -1.8f },
                { pid::eqMidFreq, 3400.0f }, { pid::eqMidGain, 2.6f }, { pid::eqHighGain, 2.4f }, { pid::eqAir, 22.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 72.0f }, { pid::glueAmount, 42.0f }, { pid::exciterAmount, 20.0f },
                { pid::reverbType, 4.0f }, { pid::reverbMix, 10.0f }, { pid::reverbTime, 0.8f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 11.0f }, { pid::delayMix, 11.0f }, { pid::delayFeedback, 12.0f }
            }
        },
        {
            "Central Cee",
            { "central cee", "doja", "sprinter", "uk drill", "drill" },
            "Cadeia Central Cee / UK Drill: grave firme limpo, corte cirúrgico nos 350Hz, FET seco, brilho nítido e Room curto.",
            "Central Cee UK Drill lead: tight 105 Hz low cut, scooped 350 Hz mud, dry FET slam and snappy Ambiance.",
            {
                { pid::tuneRetuneSpeed, 24.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 36.0f }, { pid::gateThreshold, -55.0f }, { pid::gateAmount, 42.0f },
                { pid::eqCharacter, 4.0f }, { pid::eqLowCut, 106.0f }, { pid::eqLowGain, -1.4f },
                { pid::eqMidFreq, 360.0f }, { pid::eqMidGain, -2.0f }, { pid::eqHighGain, 2.4f }, { pid::eqAir, 24.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 68.0f }, { pid::glueAmount, 36.0f },
                { pid::reverbType, 12.0f }, { pid::reverbMix, 9.0f }, { pid::reverbTime, 0.75f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 11.0f }, { pid::delayMix, 9.0f }
            }
        },
        {
            "Justin Bieber",
            { "justin bieber", "jb", "peaches", "ghost", "purpose" },
            "Cadeia Justin Bieber: pop/R&B limpo e brilhante, Smooth/Silk comprimido, Short Plate arejado e afinação polida.",
            "Justin Bieber polished pop-R&B: glossy Modern top-end, Silk control, sparkling Short Plate & stereo Widener.",
            {
                { pid::tuneScale, 1.0f }, { pid::tuneRetuneSpeed, 52.0f },
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, {pid::tuneAmount, 84.0f},
                { pid::deesserAmount, 38.0f },
                { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 94.0f }, { pid::eqHighGain, 2.5f }, { pid::eqAir, 36.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 50.0f }, { pid::glueAmount, 34.0f }, { pid::exciterAmount, 22.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 19.0f }, { pid::reverbTime, 1.7f }, { pid::reverbTone, 10.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 6.0f }, { pid::delayMix, 12.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 20.0f }
            }
        },
        {
            "Bruno Mars",
            { "bruno mars", "silk sonic", "24k magic", "leave the door open", "die with a smile" },
            "Cadeia Bruno Mars: brilho Classic vintage rico, Tube Drive quentinho sutil, Plate clássico e presença energética.",
            "Bruno Mars retro-pop polish: Classic EQ punch, Analog Warmth, energetic Punch compression and Plate reverb.",
            {
                { pid::tuneRetuneSpeed, 22.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 86.0f }, { pid::eqLowGain, 1.0f },
                { pid::eqMidFreq, 2200.0f }, { pid::eqMidGain, 1.8f }, { pid::eqHighGain, 2.2f }, { pid::eqAir, 26.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 58.0f }, { pid::glueAmount, 36.0f }, { pid::tapeAmount, 26.0f },
                { pid::reverbType, 5.0f }, { pid::reverbMix, 18.0f }, { pid::reverbTime, 1.7f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 7.0f }, { pid::fx1Amount, 18.0f }
            }
        },
        {
            "Benson Boone",
            { "benson boone", "beautiful things", "in the stars" },
            "Cadeia Benson Boone: pop rock épico de arena, dinâmica controlada no grito, Clear Hall e exciter aberto.",
            "Benson Boone arena pop-rock: controlled Dynamics on big belts, Clarity lift and expansive Clear Hall.",
            {
                { pid::tuneRetuneSpeed, 26.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 36.0f },
                { pid::eqCharacter, 2.0f }, { pid::eqLowCut, 92.0f }, { pid::eqMidFreq, 2400.0f }, { pid::eqMidGain, 1.8f },
                { pid::eqHighGain, 2.2f }, { pid::eqAir, 30.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 58.0f }, { pid::glueAmount, 40.0f }, { pid::tapeAmount, 20.0f },
                { pid::reverbType, 9.0f }, { pid::reverbMix, 23.0f }, { pid::reverbTime, 2.4f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 11.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 18.0f }
            }
        },
        {
            "Teddy Swims",
            { "teddy swims", "lose control", "the door" },
            "Cadeia Teddy Swims: soul-rock encorpado, médios-graves quentes Tube, Tube Drive sutil e Chamber profundo.",
            "Teddy Swims soulful grit: warm Tube EQ, rich Analog saturation, Smooth+Glue control and soulful Chamber.",
            {
                { pid::tuneRetuneSpeed, 18.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::eqCharacter, 5.0f }, { pid::eqLowCut, 76.0f }, { pid::eqLowGain, 1.6f },
                { pid::eqMidFreq, 1700.0f }, { pid::eqMidGain, 1.4f }, { pid::eqHighGain, 1.6f }, { pid::eqAir, 20.0f },
                { pid::compCharacter, 3.0f }, { pid::compAmount, 54.0f }, { pid::glueAmount, 38.0f }, { pid::tapeAmount, 30.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 21.0f }, { pid::reverbTime, 2.0f }, { pid::reverbTone, -14.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 8.0f }, { pid::fx1Amount, 16.0f }
            }
        },
        {
            "Chase Atlantic",
            { "chase atlantic", "swim", "into it", "friends" },
            "Cadeia Chase Atlantic: alt-pop sombrio com muito espaço, Chorus largo, Dark Hall longo, delay 1/4 e Wobble sutil.",
            "Chase Atlantic nocturnal dark-pop: atmospheric Dark Hall, 1/4 echo, Chorus + Wobble texture and 68% tune.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 68.0f },
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, {pid::tuneAmount, 90.0f},
                { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 94.0f }, { pid::eqHighCut, 16200.0f },
                { pid::eqHighGain, 1.6f }, { pid::eqAir, 24.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 56.0f }, { pid::tapeAmount, 24.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 28.0f }, { pid::reverbTime, 3.0f }, { pid::reverbTone, -28.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 16.0f }, { pid::delayFeedback, 34.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 24.0f }, { pid::fx2Type, 3.0f }, { pid::fx2Amount, 12.0f }
            }
        },
        {
            "Joji",
            { "joji", "slow dancing in the dark", "glimpse of us", "sanctuary" },
            "Cadeia Joji: intimidade lo-fi suave, corte em 14kHz, Tape acolhedor, Infinite/Vintage reverb e zero estridência.",
            "Joji lo-fi melancholic R&B: warm Tube tone, 14.2 kHz soft top, dreamy Vintage/Infinite space and Lo-Fi Tape sheen.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 30.0f },
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, {pid::tuneAmount, 84.0f},
                { pid::eqCharacter, 5.0f }, { pid::eqLowCut, 80.0f }, { pid::eqHighCut, 14200.0f },
                { pid::eqLowGain, 1.6f }, { pid::eqHighGain, 0.2f }, { pid::eqAir, 14.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 44.0f }, { pid::glueAmount, 30.0f }, { pid::tapeAmount, 34.0f },
                { pid::reverbType, 11.0f }, { pid::reverbMix, 26.0f }, { pid::reverbTime, 2.8f }, { pid::reverbTone, -30.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 9.0f }, { pid::fx1Amount, 20.0f }, { pid::fx2Type, 1.0f }, { pid::fx2Amount, 18.0f }
            }
        },
        {
            "d4vd",
            { "d4vd", "romantic homicide", "here with me" },
            "Cadeia d4vd: indie-bedroom emocional, calor suave, Vintage reverb espaçoso e afinação expressiva.",
            "d4vd bedroom indie-soul: natural expressive tune, cozy low-mids, Vintage reverb and soft Tape polish.",
            {
                { pid::tuneRetuneSpeed, 34.0f },
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, {pid::tuneAmount, 84.0f},
                { pid::eqCharacter, 0.0f }, { pid::eqLowCut, 82.0f }, { pid::eqHighCut, 15600.0f },
                { pid::eqLowGain, 1.2f }, { pid::eqHighGain, 1.2f }, { pid::eqAir, 18.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 46.0f }, { pid::tapeAmount, 26.0f },
                { pid::reverbType, 11.0f }, { pid::reverbMix, 25.0f }, { pid::reverbTime, 2.6f }, { pid::reverbTone, -22.0f }
            }
        },
        {
            "Bad Bunny",
            { "bad bunny", "benito", "un verano sin ti", "reggaeton", "urbano" },
            "Cadeia Bad Bunny / Reggaeton: grave masculino firme, tune 72% melódico, Punch moderno, eco 1/8 e Short Plate.",
            "Bad Bunny Latin urbano: firm low-mid punch, 72% melodic tune, Short Plate and snappy 1/8 rhythmic delay.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 72.0f },
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, {pid::tuneAmount, 90.0f},
                { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 84.0f }, { pid::eqLowGain, 0.8f },
                { pid::eqMidFreq, 2300.0f }, { pid::eqMidGain, 1.8f }, { pid::eqHighGain, 2.2f }, { pid::eqAir, 24.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 62.0f }, { pid::glueAmount, 34.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 17.0f }, { pid::reverbTime, 1.6f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 6.0f }, { pid::delayMix, 13.0f }, { pid::delayFeedback, 24.0f }
            }
        },
        {
            "Burna Boy",
            { "burna boy", "afrobeats", "wizkid", "rema" },
            "Cadeia Burna Boy / Afrobeats: groove quente e limpo, tune 65%, Silk + Tape, Chamber tropical e eco 1/4D.",
            "Burna Boy Afrobeats: warm rhythmic bounce, 65% tune, Silk compression, Chamber reverb and 1/4D groove delay.",
            {
                { pid::tuneRetuneSpeed, 65.0f },
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, {pid::tuneAmount, 90.0f},
                { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 82.0f }, { pid::eqLowGain, 1.0f },
                { pid::eqHighGain, 1.8f }, { pid::eqAir, 24.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 54.0f }, { pid::tapeAmount, 22.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 20.0f }, { pid::reverbTime, 1.9f }, { pid::reverbTone, -10.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 4.0f }, { pid::delayMix, 14.0f }
            }
        },
        {
            "Sleep Token",
            { "sleep token", "vessel", "take me back to eden", "summoning" },
            "Cadeia Sleep Token (Vessel): voz dramática com profundidade dark, oitava -1 sutil, Arena/Infinite reverb e calor Tube.",
            "Sleep Token atmospheric alt-metal: deep -1 Oct sub-layer, rich Tube warmth and colossal Arena/Dark Hall reverb.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 40.0f },
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, {pid::tuneAmount, 84.0f},
                { pid::tuneBendOctave, 0.0f }, { pid::tuneBendFormant, -2.0f }, { pid::tuneBendMix, 15.0f },
                { pid::eqCharacter, 5.0f }, { pid::eqLowCut, 78.0f }, { pid::eqLowGain, 1.5f },
                { pid::eqHighGain, 1.8f }, { pid::eqAir, 24.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 56.0f }, { pid::glueAmount, 40.0f },
                { pid::reverbType, 13.0f }, { pid::reverbMix, 28.0f }, { pid::reverbTime, 3.4f }, { pid::reverbTone, -24.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 24.0f }
            }
        },
        {
            "Rock & Grunge (Kurt / Chester)",
            { "kurt cobain", "nirvana", "chester bennington", "linkin park", "rock", "grunge", "metal", "punk" },
            "Cadeia Rock/Grunge: compressão FET agressiva, médios presentes 2.2kHz, Tube Drive energético e Slapback + Room.",
            "Rock & Grunge vocal lead: aggressive FET punch, forward 2.2 kHz grit, Tube Drive saturation and tight Room.",
            {
                { pid::tuneOn, 0.0f },
                { pid::eqCharacter, 7.0f }, { pid::eqLowCut, 100.0f }, { pid::eqMidFreq, 2200.0f }, { pid::eqMidGain, 2.4f },
                { pid::eqHighGain, 2.0f }, { pid::eqAir, 18.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 70.0f }, { pid::glueAmount, 40.0f }, { pid::tapeAmount, 28.0f },
                { pid::reverbType, 4.0f }, { pid::reverbMix, 13.0f }, { pid::reverbTime, 1.1f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 11.0f }, { pid::delayMix, 12.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 8.0f }, { pid::fx1Amount, 28.0f }
            }
        },
        {
            "Acoustic Folk / Country (Ed / Zach)",
            { "ed sheeran", "zach bryan", "morgan wallen", "harry styles", "shawn mendes", "acoustic", "folk", "country", "acustico" },
            "Cadeia Acústica Natural: calor orgânico, compressão Smooth suave, afinação transparente (16%) e Room natural.",
            "Natural Acoustic Folk: organic Natural EQ, gentle Smooth compression, warm Tape sheen and transparent 16% tuning.",
            {
                { pid::tuneRetuneSpeed, 16.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 26.0f },
                { pid::eqCharacter, 0.0f }, { pid::eqLowCut, 78.0f }, { pid::eqLowGain, 1.2f },
                { pid::eqHighGain, 1.5f }, { pid::eqAir, 20.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 42.0f }, { pid::glueAmount, 30.0f }, { pid::tapeAmount, 20.0f },
                { pid::reverbType, 4.0f }, { pid::reverbMix, 16.0f }, { pid::reverbTime, 1.5f }, { pid::reverbTone, -8.0f }
            }
        },
        {
            "Kanye West / Kid Cudi (808s & Space)",
            { "kanye west", "kanye", "kid cudi", "cudi", "808s", "mbdtf", "donda" },
            "Cadeia Kanye / Kid Cudi: hard-tune melódico emocional (86%), calor analógico 808s, compressão densa e ambiência espacial.",
            "Kanye West / Kid Cudi: iconic 808s emotive 86% tune, warm Tape weight, Dense vocal lock and wide atmospheric Plate.",
            {
                { pid::tuneRetuneSpeed, 86.0f },
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, {pid::tuneAmount, 96.0f},
                { pid::deesserAmount, 34.0f },
                { pid::eqCharacter, 0.0f }, { pid::eqLowCut, 88.0f }, { pid::eqLowGain, 1.5f },
                { pid::eqHighGain, 2.0f }, { pid::eqAir, 24.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 64.0f }, { pid::tapeAmount, 28.0f }, { pid::glueAmount, 34.0f },
                { pid::reverbType, 3.0f }, { pid::reverbMix, 28.0f }, { pid::reverbTime, 2.6f }, { pid::reverbTone, -12.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 24.0f }
            }
        },
        {
            "Lil Uzi Vert / Swae Lee (Hyper Melodic)",
            { "lil uzi vert", "lil uzi", "uzi", "swae lee", "melodic trap" },
            "Cadeia Uzi / Swae Lee: hard-tune cristalino rápido (92%), brilho agudo Modern, graves limpos e coro espacial.",
            "Lil Uzi Vert / Swae Lee: hyper-melodic 92% retune, bright Modern high shelf, clean 112 Hz cut and lush space.",
            {
                { pid::tuneRetuneSpeed, 92.0f },
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, {pid::tuneAmount, 96.0f},
                { pid::deesserAmount, 44.0f },
                { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 112.0f }, { pid::eqLowGain, -1.2f },
                { pid::eqHighGain, 3.2f }, { pid::eqAir, 38.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 68.0f }, { pid::exciterAmount, 24.0f },
                { pid::reverbType, 3.0f }, { pid::reverbMix, 24.0f }, { pid::reverbTime, 1.9f }, { pid::reverbTone, 10.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 20.0f }
            }
        },
        {
            "Rod Wave / Polo G (Pain Soul)",
            { "rod wave", "polo g", "pain trap", "pain rap", "soul trap" },
            "Cadeia Rod Wave / Polo G: voz emocional cheia de alma, afinação melódica (74%), calor no médio-grave e Plate profundo.",
            "Rod Wave / Polo G: rich pain-trap chest weight, soulful 74% retune, Smooth dynamics and expressive Plate tail.",
            {
                { pid::tuneRetuneSpeed, 74.0f },
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, {pid::tuneAmount, 90.0f},
                { pid::deesserAmount, 36.0f },
                { pid::eqCharacter, 0.0f }, { pid::eqLowCut, 84.0f }, { pid::eqLowGain, 1.6f },
                { pid::eqHighGain, 2.2f }, { pid::eqAir, 26.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 62.0f }, { pid::tapeAmount, 22.0f }, { pid::glueAmount, 32.0f },
                { pid::reverbType, 3.0f }, { pid::reverbMix, 25.0f }, { pid::reverbTime, 2.2f }, { pid::reverbTone, -6.0f }
            }
        },
        {
            "Pop Smoke (Brooklyn Drill Bass)",
            { "pop smoke", "brooklyn drill", "uk drill", "drill" },
            "Cadeia Pop Smoke / Drill: sub-peso masculino agressivo, corte baixo a 72 Hz, textura saturada e compressão Dense firme.",
            "Pop Smoke / Drill: heavy baritone chest presence, 72 Hz low cut, gritty Tape saturation and tight Dense punch.",
            {
                { pid::tuneRetuneSpeed, 62.0f },
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, {pid::tuneAmount, 90.0f},
                { pid::deesserAmount, 34.0f },
                { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 72.0f }, { pid::eqLowGain, 2.4f },
                { pid::eqHighGain, 2.4f }, { pid::eqAir, 18.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 74.0f }, { pid::tapeAmount, 34.0f }, { pid::exciterAmount, 20.0f },
                { pid::reverbType, 4.0f }, { pid::reverbMix, 14.0f }, { pid::reverbTime, 1.2f }, { pid::reverbTone, -14.0f }
            }
        },
        {
            "J. Cole (Clean Boom-Bap Storyteller)",
            { "j. cole", "j cole", "dreamville", "boom bap", "boombap", "lyrical rap" },
            "Cadeia J. Cole / Boom-Bap: voz frontal seca e natural, quase sem auto-tune (12%), clareza lírica e Room sutil.",
            "J. Cole / Boom-Bap: dry upfront lyrical clarity, minimal 12% tune, natural warmth and subtle studio Room.",
            {
                { pid::tuneRetuneSpeed, 12.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 32.0f },
                { pid::eqCharacter, 0.0f }, { pid::eqLowCut, 86.0f }, { pid::eqLowGain, 0.8f },
                { pid::eqHighGain, 2.0f }, { pid::eqAir, 18.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 60.0f }, { pid::tapeAmount, 22.0f }, { pid::glueAmount, 28.0f },
                { pid::reverbType, 4.0f }, { pid::reverbMix, 9.0f }, { pid::reverbTime, 0.9f }, { pid::reverbTone, -10.0f }
            }
        },
        {
            "JVKE / Sombr (Cinematic Alt-Pop)",
            { "jvke", "sombr", "golden hour", "cinematic pop" },
            "Cadeia JVKE / Sombr: dinâmica cinematográfica, afinação suave Studio (38%), ar brilhante e cauda de Plate longa.",
            "JVKE / Sombr: silky cinematic Alt-Pop, 38% Studio pitch, airy high sheen and lush glowing Plate reverb.",
            {
                { pid::tuneRetuneSpeed, 38.0f },
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, {pid::tuneAmount, 84.0f},
                { pid::deesserAmount, 35.0f },
                { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 96.0f }, { pid::eqLowGain, 0.4f },
                { pid::eqHighGain, 2.6f }, { pid::eqAir, 36.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 56.0f }, { pid::glueAmount, 30.0f },
                { pid::reverbType, 3.0f }, { pid::reverbMix, 30.0f }, { pid::reverbTime, 2.8f }, { pid::reverbTone, 8.0f }
            }
        },
        {
            "Coldplay / Chris Martin (Stadium Air)",
            { "coldplay", "chris martin", "stadium pop", "anthem rock" },
            "Cadeia Coldplay / Stadium: médio quente aberto, afinação discreta (22%), brilho arejado e Plate expansivo de arena.",
            "Coldplay / Chris Martin: anthemic open mids, subtle 22% Studio tune, warm Tape sheen and wide stadium Plate.",
            {
                { pid::tuneRetuneSpeed, 22.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 30.0f },
                { pid::eqCharacter, 0.0f }, { pid::eqLowCut, 88.0f }, { pid::eqLowGain, 0.9f },
                { pid::eqHighGain, 2.1f }, { pid::eqAir, 28.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 52.0f }, { pid::tapeAmount, 20.0f }, { pid::glueAmount, 32.0f },
                { pid::reverbType, 3.0f }, { pid::reverbMix, 28.0f }, { pid::reverbTime, 2.7f }, { pid::reverbTone, 4.0f }
            }
        },
        {
            "Bring Me The Horizon (Modern Alt-Rock)",
            { "bring me the horizon", "bmth", "oli sykes", "post hardcore", "alt rock", "metalcore" },
            "Cadeia BMTH / Alt-Rock: presença agressiva nos médios altos, exciter intenso, compressão densa e ambiente curto controlado.",
            "Bring Me The Horizon: aggressive modern rock bite, Dense vocal clamp, Tape grit and tight controlled space.",
            {
                { pid::tuneRetuneSpeed, 48.0f },
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, {pid::tuneAmount, 84.0f},
                { pid::deesserAmount, 38.0f },
                { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 108.0f }, { pid::eqLowGain, -1.0f },
                { pid::eqHighGain, 3.4f }, { pid::eqAir, 32.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 76.0f }, { pid::tapeAmount, 30.0f }, { pid::exciterAmount, 34.0f },
                { pid::reverbType, 4.0f }, { pid::reverbMix, 18.0f }, { pid::reverbTime, 1.5f }, { pid::reverbTone, 6.0f }
            }
        },
        {
            "Rauw Alejandro / Feid (Reggaeton Urbano)",
            { "rauw alejandro", "rauw", "feid", "ferxxo", "reggaeton", "urbano" },
            "Cadeia Rauw / Feid: vocal latino brilhante com auto-tune (78%), presença pop moderna, graves limpos e Short Plate rítmico.",
            "Rauw Alejandro / Feid: crisp Urbano Latino polish, 78% tune, clean 106 Hz low cut, airy sheen and tight Plate.",
            {
                { pid::tuneRetuneSpeed, 78.0f },
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, {pid::tuneAmount, 96.0f},
                { pid::deesserAmount, 42.0f },
                { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 106.0f }, { pid::eqLowGain, -0.6f },
                { pid::eqHighGain, 2.8f }, { pid::eqAir, 36.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 64.0f }, { pid::exciterAmount, 22.0f },
                { pid::reverbType, 3.0f }, { pid::reverbMix, 20.0f }, { pid::reverbTime, 1.6f }, { pid::reverbTone, 10.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 16.0f }
            }
        },

        // ================= FEMALE INTERNATIONAL ARTISTS =================
        {
            "SZA",
            { "sza", "sos", "ctrl", "kill bill", "snooze" },
            "Cadeia SZA: R&B sedoso etéreo, brilho suave sem sibilância, Silk + Tape, Chamber luxuriante e Chorus delicado.",
            "SZA velvety R&B lead: warm Classic low-mids, de-essed silky air, Silk comp, Chamber reverb & subtle Chorus.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 38.0f },
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, {pid::tuneAmount, 84.0f},
                { pid::deesserAmount, 42.0f }, { pid::deesserFocus, 7100.0f },
                { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 90.0f }, { pid::eqHighCut, 16800.0f },
                { pid::eqLowGain, 0.8f }, { pid::eqHighGain, 1.8f }, { pid::eqAir, 28.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 50.0f }, { pid::glueAmount, 34.0f }, { pid::tapeAmount, 26.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 23.0f }, { pid::reverbTime, 2.3f }, { pid::reverbTone, -14.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 12.0f }, { pid::delayTone, -28.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 14.0f }, { pid::fx2Type, 1.0f }, { pid::fx2Amount, 18.0f }
            }
        },
        {
            "Billie Eilish",
            { "billie eilish", "billie", "bad guy", "birds of a feather", "happier than ever" },
            "Cadeia Billie Eilish: intimidade ASMR bem perto do microfone, graves quentes, ar delicado e Ambiance curtíssimo.",
            "Billie Eilish intimate close-mic: whisper-ready warmth, gentle Smooth leveling, 12% natural tune and cozy Ambiance.",
            {
                { pid::tuneRetuneSpeed, 12.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 34.0f }, { pid::gateThreshold, -66.0f }, { pid::gateAmount, 18.0f },
                { pid::eqCharacter, 5.0f }, { pid::eqLowCut, 72.0f }, { pid::eqLowGain, 2.0f },
                { pid::eqMidFreq, 420.0f }, { pid::eqMidGain, -1.2f }, { pid::eqHighGain, 1.4f }, { pid::eqAir, 28.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 46.0f }, { pid::glueAmount, 36.0f }, { pid::tapeAmount, 24.0f },
                { pid::reverbType, 12.0f }, { pid::reverbMix, 11.0f }, { pid::reverbTime, 0.9f }, { pid::reverbTone, -18.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 14.0f }
            }
        },
        {
            "Ariana Grande",
            { "ariana grande", "ariana", "eternal sunshine", "we cant be friends", "positions" },
            "Cadeia Ariana Grande: brilho cristalino Uptown, Ar luminoso a 38%, De-Esser preciso, Short Plate e largura pop.",
            "Ariana Grande glossy pop: bright Uptown sheen, silky 38% Air, controlled sibilance, Short Plate & pop Widener.",
            {
                { pid::tuneScale, 1.0f }, { pid::tuneRetuneSpeed, 34.0f },
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, {pid::tuneAmount, 84.0f},
                { pid::deesserAmount, 46.0f }, { pid::deesserFocus, 7400.0f },
                { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 108.0f }, { pid::eqLowGain, -1.5f },
                { pid::eqHighGain, 2.6f }, { pid::eqAir, 38.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 52.0f }, { pid::glueAmount, 36.0f }, { pid::exciterAmount, 20.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 21.0f }, { pid::reverbTime, 2.0f }, { pid::reverbTone, 14.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 6.0f }, { pid::delayMix, 11.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 24.0f }
            }
        },
        {
            "Dua Lipa",
            { "dua lipa", "levitating", "houdini", "future nostalgia", "training season" },
            "Cadeia Dua Lipa: pop-disco na cara, compressão Punch firme, médios definidos, Digital reverb nítido e eco 1/8.",
            "Dua Lipa nu-disco pop: punchy Modern forward lead, firm Punch+Glue dynamics and glossy Digital reverb.",
            {
                { pid::tuneRetuneSpeed, 32.0f },
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, {pid::tuneAmount, 84.0f},
                { pid::deesserAmount, 40.0f },
                { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 98.0f }, { pid::eqMidFreq, 2400.0f }, { pid::eqMidGain, 1.6f },
                { pid::eqHighGain, 2.4f }, { pid::eqAir, 30.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 58.0f }, { pid::glueAmount, 36.0f },
                { pid::reverbType, 3.0f }, { pid::reverbMix, 16.0f }, { pid::reverbTime, 1.5f }, { pid::reverbTone, 8.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 6.0f }, { pid::delayMix, 10.0f }
            }
        },
        {
            "Taylor Swift",
            { "taylor swift", "cruel summer", "tortured poets", "1989", "folklore" },
            "Cadeia Taylor Swift: pop narrativo super-limpo, médio-agudos polidos, Smooth + Glue e Plate clássico equilibrado.",
            "Taylor Swift radio-ready pop: balanced Clarity storytelling vocal, Smooth+Glue control and glossy Plate.",
            {
                { pid::tuneRetuneSpeed, 24.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 36.0f },
                { pid::eqCharacter, 2.0f }, { pid::eqLowCut, 94.0f }, { pid::eqHighGain, 2.0f }, { pid::eqAir, 26.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 48.0f }, { pid::glueAmount, 36.0f }, { pid::tapeAmount, 18.0f },
                { pid::reverbType, 5.0f }, { pid::reverbMix, 18.0f }, { pid::reverbTime, 1.8f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 16.0f }
            }
        },
        {
            "Adele",
            { "adele", "hello", "easy on me", "someone like you" },
            "Cadeia Adele: calor clássico rico em corpo, dinâmica controlada sem esmagar, Clear Hall majestoso e zero autotune artificial.",
            "Adele timeless ballad vocal: rich Classic chest warmth, transparent Smooth leveling and lush Clear Hall.",
            {
                { pid::tuneRetuneSpeed, 10.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 32.0f },
                { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 78.0f }, { pid::eqLowGain, 1.4f },
                { pid::eqHighGain, 1.5f }, { pid::eqAir, 22.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 44.0f }, { pid::glueAmount, 38.0f }, { pid::tapeAmount, 22.0f },
                { pid::reverbType, 9.0f }, { pid::reverbMix, 23.0f }, { pid::reverbTime, 2.5f }, { pid::reverbTone, -6.0f }
            }
        },
        {
            "Lana Del Rey",
            { "lana del rey", "summertime sadness", "video games", "west coast" },
            "Cadeia Lana Del Rey: cinema vintage anos 60, Tape quente, Vintage reverb etéreo e agudos acetinados.",
            "Lana Del Rey vintage noir: smoky Tube tone, warm Tape saturation, dreamy Vintage reverb & subtle Lo-Fi warmth.",
            {
                { pid::tuneRetuneSpeed, 18.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::eqCharacter, 5.0f }, { pid::eqLowCut, 82.0f }, { pid::eqHighCut, 14600.0f },
                { pid::eqLowGain, 1.5f }, { pid::eqHighGain, 0.8f }, { pid::eqAir, 18.0f },
                { pid::compCharacter, 3.0f }, { pid::compAmount, 46.0f }, { pid::tapeAmount, 34.0f },
                { pid::reverbType, 11.0f }, { pid::reverbMix, 27.0f }, { pid::reverbTime, 2.9f }, { pid::reverbTone, -26.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 7.0f }, { pid::fx1Amount, 20.0f }, { pid::fx2Type, 1.0f }, { pid::fx2Amount, 18.0f }
            }
        },
        {
            "Rihanna / Beyonce",
            { "rihanna", "beyonce", "diamonds", "umbrella", "halo", "cuff it" },
            "Cadeia Rihanna / Beyoncé: impacto R&B/Pop grande, Punch firme, presença brilhante, Plate largo e eco 1/4.",
            "Rihanna / Beyonce powerhouse pop-R&B: big Punch+Glue forward presence, sparkling Plate and 1/4 echo.",
            {
                { pid::tuneRetuneSpeed, 26.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 38.0f },
                { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 92.0f }, { pid::eqMidFreq, 2400.0f }, { pid::eqMidGain, 1.6f },
                { pid::eqHighGain, 2.4f }, { pid::eqAir, 32.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 56.0f }, { pid::glueAmount, 38.0f }, { pid::exciterAmount, 20.0f },
                { pid::reverbType, 5.0f }, { pid::reverbMix, 21.0f }, { pid::reverbTime, 2.1f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 12.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 20.0f }
            }
        },
        {
            "Olivia Rodrigo / Hayley",
            { "olivia rodrigo", "vampire", "good 4 u", "drivers license", "hayley williams", "paramore" },
            "Cadeia Olivia Rodrigo / Pop-Punk: energia pop-rock direta, Punch + Tube Drive leve, brilho nítido e Room curto.",
            "Olivia Rodrigo / Paramore alt-pop rock: punchy Contour mids, energetic Drive edge and crisp Short Plate.",
            {
                { pid::tuneRetuneSpeed, 22.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 36.0f },
                { pid::eqCharacter, 7.0f }, { pid::eqLowCut, 98.0f }, { pid::eqMidFreq, 2500.0f }, { pid::eqMidGain, 2.0f },
                { pid::eqHighGain, 2.2f }, { pid::eqAir, 26.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 62.0f }, { pid::glueAmount, 36.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 16.0f }, { pid::reverbTime, 1.5f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 8.0f }, { pid::fx1Amount, 18.0f }
            }
        },
        {
            "Sabrina Carpenter / Tate",
            { "sabrina carpenter", "espresso", "please please please", "tate mcrae", "greedy", "chappell roan" },
            "Cadeia Pop Atual (Sabrina / Tate): brilho sedoso Uptown, ar leve 34%, De-Esser cirúrgico e Short Plate polido.",
            "Sabrina Carpenter / Tate McRae modern pop: silky Uptown air, Silk compression, crisp Short Plate and Widener.",
            {
                { pid::tuneRetuneSpeed, 38.0f },
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, {pid::tuneAmount, 84.0f},
                { pid::deesserAmount, 42.0f }, { pid::deesserFocus, 7300.0f },
                { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 104.0f }, { pid::eqLowGain, -1.2f },
                { pid::eqHighGain, 2.4f }, { pid::eqAir, 34.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 52.0f }, { pid::glueAmount, 34.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 18.0f }, { pid::reverbTime, 1.7f }, { pid::reverbTone, 10.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 6.0f }, { pid::delayMix, 10.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 22.0f }
            }
        },
        {
            "Isabel LaRosa / Dark Pop",
            { "isabel larosa", "im yours", "older", "artemas", "cigarettes after sex" },
            "Cadeia Dark Alt-Pop: suspiro íntimo com Chorus largo, Dark Hall longo, ar suave e textura hipnótica.",
            "Isabel LaRosa / Alt Dark-Pop: breathy whisper clarity, dreamy Chorus width and deep Dark Hall.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 45.0f },
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, {pid::tuneAmount, 84.0f},
                { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 92.0f }, { pid::eqHighCut, 16000.0f },
                { pid::eqHighGain, 1.6f }, { pid::eqAir, 26.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 50.0f }, { pid::tapeAmount, 24.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 28.0f }, { pid::reverbTime, 3.0f }, { pid::reverbTone, -26.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 24.0f }, { pid::fx2Type, 1.0f }, { pid::fx2Amount, 22.0f }
            }
        },
        {
            "Doja Cat / Female Rap",
            { "doja cat", "nicki minaj", "cardi b", "ice spice", "paint the town red" },
            "Cadeia Doja Cat / Rap Feminino: dicção super rápida, FET punch na frente, graves limpos e brilho Modern.",
            "Doja Cat / Female Rap: tight 115 Hz low cut, snappy FET compression, crisp 3.2 kHz bite and dry Plate.",
            {
                { pid::tuneRetuneSpeed, 52.0f },
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, {pid::tuneAmount, 84.0f},
                { pid::deesserAmount, 42.0f },
                { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 114.0f }, { pid::eqLowGain, -1.6f },
                { pid::eqMidFreq, 3200.0f }, { pid::eqMidGain, 2.2f }, { pid::eqHighGain, 2.3f }, { pid::eqAir, 28.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 66.0f }, { pid::glueAmount, 36.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 13.0f }, { pid::reverbTime, 1.1f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 9.0f }, { pid::delayMix, 10.0f }
            }
        },
        {
            "Rosalia / Karol G / Latin",
            { "rosalia", "motomami", "karol g", "shakira", "tqg", "despecha" },
            "Cadeia Rosalía / Pop Latino: brilho presente, autotune expressivo, Punch moderno, Slapback curto e largura pop.",
            "Rosalia / Karol G Latin pop: bright forward presence, rhythmic Punch+Glue, clean Short Plate & 1/8 groove echo.",
            {
                { pid::tuneRetuneSpeed, 56.0f },
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, {pid::tuneAmount, 90.0f},
                { pid::deesserAmount, 40.0f },
                { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 102.0f }, { pid::eqMidFreq, 2500.0f }, { pid::eqMidGain, 1.8f },
                { pid::eqHighGain, 2.2f }, { pid::eqAir, 32.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 58.0f }, { pid::glueAmount, 34.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 17.0f }, { pid::reverbTime, 1.5f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 6.0f }, { pid::delayMix, 12.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 20.0f }
            }
        },
        {
            "Amy Winehouse / Jorja Smith / Tems",
            { "amy winehouse", "jorja smith", "tems", "her", "kali uchis", "summer walker", "amy" },
            "Cadeia Neo-Soul Vintage (Amy / Jorja / Tems): timbre Tube analógico quente, fita 32%, Spring/Vintage reverb e afinação orgânica.",
            "Neo-Soul / Vintage Soul: rich Tube body, warm Tape sheen, soulful Chamber/Vintage space and natural 14% pitch.",
            {
                { pid::tuneRetuneSpeed, 16.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::eqCharacter, 5.0f }, { pid::eqLowCut, 82.0f }, { pid::eqHighCut, 15200.0f },
                { pid::eqLowGain, 1.5f }, { pid::eqHighGain, 1.0f }, { pid::eqAir, 18.0f },
                { pid::compCharacter, 3.0f }, { pid::compAmount, 48.0f }, { pid::glueAmount, 34.0f }, { pid::tapeAmount, 32.0f },
                { pid::reverbType, 11.0f }, { pid::reverbMix, 21.0f }, { pid::reverbTime, 2.0f }, { pid::reverbTone, -22.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 7.0f }, { pid::fx1Amount, 18.0f }
            }
        },
        {
            "Charli XCX / PinkPantheress",
            { "charli xcx", "brat", "pinkpantheress", "hyperpop", "club" },
            "Cadeia Hyperpop / UK Garage: brilho cristalino agressivo, hard-tune 90%, compressão Dense e brilho digital.",
            "Charli XCX / Hyperpop: bright crisp digital bite, 90% hyper-tune, Dense lock and tight Short Plate.",
            {
                { pid::tuneRetuneSpeed, 90.0f },
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, {pid::tuneAmount, 96.0f},
                { pid::deesserAmount, 42.0f },
                { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 118.0f }, { pid::eqLowGain, -1.8f },
                { pid::eqHighGain, 3.0f }, { pid::eqAir, 40.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 68.0f }, { pid::exciterAmount, 28.0f },
                { pid::reverbType, 3.0f }, { pid::reverbMix, 16.0f }, { pid::reverbTime, 1.3f }, { pid::reverbTone, 16.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 22.0f }
            }
        },
        {
            "Gracie Abrams (Bedroom Whisper Pop)",
            { "gracie abrams", "gracie", "bedroom pop", "sad acoustic pop" },
            "Cadeia Gracie Abrams: voz íntima de quarto próxima ao microfone, afinação leve Studio (20%), calor suave e Room delicado.",
            "Gracie Abrams: intimate close-mic whisper pop, gentle 20% Studio tune, warm Tape air and delicate acoustic Room.",
            {
                { pid::tuneRetuneSpeed, 20.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 36.0f },
                { pid::eqCharacter, 0.0f }, { pid::eqLowCut, 92.0f }, { pid::eqLowGain, 0.9f },
                { pid::eqHighGain, 2.2f }, { pid::eqAir, 32.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 48.0f }, { pid::tapeAmount, 18.0f }, { pid::glueAmount, 26.0f },
                { pid::reverbType, 4.0f }, { pid::reverbMix, 17.0f }, { pid::reverbTime, 1.6f }, { pid::reverbTone, -4.0f }
            }
        },
        {
            "Lady Gaga / Miley Cyrus (Rock Power Pop)",
            { "lady gaga", "gaga", "miley cyrus", "miley", "power diva", "glam pop" },
            "Cadeia Lady Gaga / Miley: potência vocal poderosa, saturação analógica quente, presença forte nos médios e Plate de palco.",
            "Lady Gaga / Miley Cyrus: powerhouse belt authority, warm Tape saturation, forward punchy mids and stadium Plate.",
            {
                { pid::tuneRetuneSpeed, 30.0f },
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, {pid::tuneAmount, 84.0f},
                { pid::deesserAmount, 38.0f },
                { pid::eqCharacter, 0.0f }, { pid::eqLowCut, 96.0f }, { pid::eqLowGain, 0.8f },
                { pid::eqHighGain, 2.6f }, { pid::eqAir, 30.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 68.0f }, { pid::tapeAmount, 28.0f }, { pid::exciterAmount, 22.0f },
                { pid::reverbType, 3.0f }, { pid::reverbMix, 23.0f }, { pid::reverbTime, 2.1f }, { pid::reverbTone, 4.0f }
            }
        },

        // ================= LUSOPHONE ARTISTS (PT & BR) =================
        {
            "Slow J",
            { "slow j", "afro fado", "tambem sonhar", "tinta" },
            "Cadeia Slow J: equilíbrio orgânico intimista, calor analógico, afinação natural suave (24%), Chamber escuro e Tape acolhedor.",
            "Slow J Lusophone alt-soul: organic Classic warmth, subtle 24% natural tune, rich Tape and cozy Chamber.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 24.0f },
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, {pid::tuneAmount, 76.0f},
                { pid::deesserAmount, 32.0f },
                { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 82.0f }, { pid::eqHighCut, 16200.0f },
                { pid::eqLowGain, 1.3f }, { pid::eqMidFreq, 1800.0f }, { pid::eqMidGain, 1.1f }, { pid::eqHighGain, 1.4f }, { pid::eqAir, 22.0f },
                { pid::compCharacter, 3.0f }, { pid::compAmount, 52.0f }, { pid::glueAmount, 36.0f }, { pid::tapeAmount, 28.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 19.0f }, { pid::reverbTime, 1.9f }, { pid::reverbTone, -18.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 10.0f }, { pid::delayTone, -30.0f }
            }
        },
        {
            "Plutónio",
            { "plutonio", "cafeína", "cafeina", "meu deus", "luxuria" },
            "Cadeia Plutónio: trap/R&B tuga polido, tune melódico a 76%, presença clara na cara, Dark Hall limpo e delay 1/4 com ducking.",
            "Plutonio PT melodic trap/R&B: 76% melodic tune, modern clarity, Punch+Glue lock and clean Dark Hall.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 76.0f },
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, {pid::tuneAmount, 90.0f},
                { pid::deesserAmount, 38.0f },
                { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 94.0f }, { pid::eqLowGain, -0.8f },
                { pid::eqMidFreq, 2400.0f }, { pid::eqMidGain, 1.8f }, { pid::eqHighGain, 2.2f }, { pid::eqAir, 26.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 60.0f }, { pid::glueAmount, 34.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 20.0f }, { pid::reverbTime, 2.1f }, { pid::reverbTone, -16.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 13.0f }, { pid::spaceDuck, 62.0f }
            }
        },
        {
            "Wet Bed Gang / Dillaz / Hip-Hop PT",
            { "wet bed gang", "dillaz", "profjam", "piruka", "lon3r johny", "bispo", "ivandro", "tuga" },
            "Cadeia Hip-Hop PT moderno: punch forte nos médios, graves limpos sem lama, Short Plate apertado e eco curto.",
            "Modern Portuguese Hip-Hop: clean 102 Hz low cut, punchy FET compression and tight Short Plate.",
            {
                { pid::tuneRetuneSpeed, 58.0f },
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, {pid::tuneAmount, 90.0f},
                { pid::deesserAmount, 38.0f },
                { pid::eqCharacter, 2.0f }, { pid::eqLowCut, 102.0f }, { pid::eqLowGain, -1.2f },
                { pid::eqMidFreq, 2600.0f }, { pid::eqMidGain, 1.9f }, { pid::eqHighGain, 2.0f }, { pid::eqAir, 22.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 64.0f }, { pid::glueAmount, 36.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 14.0f }, { pid::reverbTime, 1.4f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 6.0f }, { pid::delayMix, 10.0f }
            }
        },
        {
            "Matuê / Teto / Veigh (Trap BR)",
            { "matue", "teto", "veigh", "30praum", "maquina do tempo", "l7nnon", "filipe ret", "trap br" },
            "Cadeia Trap BR (Matuê / Veigh): autotune espacial a 86%, brilho agudo cristalino, Dark Hall largo e delay 1/4 com ducking.",
            "Brazilian Trap (Matue / Veigh): 86% melodic tune, modern glossy air, spacious Dark Hall & ducked 1/4 echo.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 86.0f },
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, {pid::tuneAmount, 96.0f},
                { pid::deesserAmount, 40.0f },
                { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 98.0f }, { pid::eqLowGain, -1.2f },
                { pid::eqHighGain, 2.4f }, { pid::eqAir, 32.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 64.0f }, { pid::glueAmount, 36.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 23.0f }, { pid::reverbTime, 2.4f }, { pid::reverbTone, -14.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 14.0f }, { pid::spaceDuck, 64.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 22.0f }
            }
        },
        {
            "Bárbara Bandeira / Anitta / Pop PT-BR",
            { "barbara bandeira", "nenny", "anitta", "luisa sonza", "iza", "marilia mendonca", "gusttavo lima" },
            "Cadeia Pop PT/BR comercial: voz brilhante e sedosa na cara, De-Esser preciso, Short Plate limpo e largura moderna.",
            "Commercial PT/BR Pop lead: silky Uptown shine, Silk+Glue polish, clean Short Plate & stereo Widener.",
            {
                { pid::tuneRetuneSpeed, 34.0f },
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, {pid::tuneAmount, 84.0f},
                { pid::deesserAmount, 40.0f },
                { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 96.0f }, { pid::eqHighGain, 2.4f }, { pid::eqAir, 34.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 54.0f }, { pid::glueAmount, 36.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 18.0f }, { pid::reverbTime, 1.7f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 6.0f }, { pid::delayMix, 11.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 20.0f }
            }
        },

        // ================= VOCAL ROLES: BGV, HARMONIES, AD-LIBS =================
        {
            "Background Vocals (BGV)",
            { "background vocals", "background vocal", "bgv", "backing vocals", "voz de fundo", "vozes de fundo", "coro", "cama vocal", "choir" },
            "Preset Background Vocals (BGV): médios recortados a 1.8kHz (-3.2 dB) para não tapar o lead, mais compressão, Chamber largo e Chorus + Widener.",
            "Background Vocals (BGV) bed: mid-scooped at 1.8 kHz so lead shines in front, Silk glue, wide Chamber & Chorus.",
            {
                { pid::tuneRetuneSpeed, 55.0f },
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, {pid::tuneAmount, 90.0f},
                { pid::deesserAmount, 46.0f },
                { pid::eqCharacter, 4.0f }, { pid::eqLowCut, 135.0f }, { pid::eqHighCut, 14500.0f },
                { pid::eqLowGain, -1.5f }, { pid::eqMidFreq, 1800.0f }, { pid::eqMidGain, -3.2f }, { pid::eqMidQ, 0.9f },
                { pid::eqHighGain, -0.8f }, { pid::eqAir, 14.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 62.0f }, { pid::glueAmount, 44.0f }, { pid::tapeAmount, 24.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 30.0f }, { pid::reverbTime, 2.6f }, { pid::reverbTone, -22.0f },
                { pid::spaceDuck, 30.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 28.0f },
                { pid::fx2Type, 1.0f }, { pid::fx2Amount, 42.0f }, { pid::fx2PostSpace, 1.0f }
            }
        },
        {
            "Harmony High (+1 Oct)",
            { "harmonia alta", "harmony high", "oitava acima", "+1 oct", "high harmony" },
            "Harmonia (+1 Oitava): camada aguda misturada suavemente (-1.5kHz recuado), formante natural, ar suave e Widener.",
            "High Harmony (+1 Oct): clean octave-above layer blended cleanly behind lead with Chorus and soft Plate.",
            {
                { pid::tuneRetuneSpeed, 62.0f },
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, {pid::tuneAmount, 90.0f},
                { pid::tuneBendOctave, 2.0f }, { pid::tuneBendFormant, 0.0f }, { pid::tuneBendMix, 42.0f },
                { pid::deesserAmount, 44.0f },
                { pid::eqCharacter, 4.0f }, { pid::eqLowCut, 145.0f }, { pid::eqMidFreq, 1900.0f }, { pid::eqMidGain, -2.5f },
                { pid::eqHighGain, 1.2f }, { pid::eqAir, 24.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 58.0f }, { pid::glueAmount, 40.0f },
                { pid::reverbType, 5.0f }, { pid::reverbMix, 26.0f }, { pid::reverbTime, 2.3f }, { pid::reverbTone, -12.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 36.0f }
            }
        },
        {
            "Harmony Deep (-1 Oct)",
            { "harmonia grave", "harmonia baixa", "oitava abaixo", "-1 oct", "deep harmony", "low harmony", "harmonia", "harmonias", "harmony", "harmonies" },
            "Harmonia Grave / Encorpada (-1 Oitava): camada de peso por baixo da voz principal, formante afinado e Chamber suave.",
            "Deep Harmony Layer (-1 Oct): thick sub-octave vocal support with clean formants and lush Chamber.",
            {
                { pid::tuneRetuneSpeed, 60.0f },
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, {pid::tuneAmount, 90.0f},
                { pid::tuneBendOctave, 0.0f }, { pid::tuneBendFormant, -1.5f }, { pid::tuneBendMix, 38.0f },
                { pid::deesserAmount, 38.0f },
                { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 92.0f }, { pid::eqMidFreq, 1800.0f }, { pid::eqMidGain, -2.4f },
                { pid::eqHighGain, 0.6f }, { pid::eqAir, 14.0f },
                { pid::compCharacter, 3.0f }, { pid::compAmount, 56.0f }, { pid::glueAmount, 38.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 24.0f }, { pid::reverbTime, 2.1f }, { pid::reverbTone, -20.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 32.0f }
            }
        },
        {
            "Ad-Lib Cavern Echo",
            { "adlib", "ad-lib", "ad lib", "adlibs", "backing adlib" },
            "Cadeia Ad-Lib: filtro limpo (180Hz-12kHz) para encaixar nos lados, eco 1/4 com bastante feedback e Dark Hall largo.",
            "Trap Ad-Lib Cavern: filtered vocal band, wide Widener, Dark Hall & bouncing 1/4 echo repeats.",
            {
                { pid::tuneRetuneSpeed, 84.0f },
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, {pid::tuneAmount, 96.0f},
                { pid::eqCharacter, 4.0f }, { pid::eqLowCut, 180.0f }, { pid::eqHighCut, 12000.0f },
                { pid::eqMidFreq, 2000.0f }, { pid::eqMidGain, 1.6f }, { pid::eqAir, 12.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 62.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 32.0f }, { pid::reverbTime, 3.2f }, { pid::reverbTone, -20.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 24.0f }, { pid::delayFeedback, 46.0f },
                { pid::spaceDuck, 30.0f }, { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 38.0f }
            }
        }
    };
    return db;
}

void applyKeyAndScale(const juce::String& norm,
                      const VocalProfile& profile,
                      bool matchedFull,
                      const std::function<void(const char*, float)>& setP,
                      std::vector<juce::String>& notes,
                      bool isPt)
{
    static constexpr std::array<std::pair<const char*, int>, 17> keyMap {{
        { "c#", 1 }, { "db", 1 }, { "d#", 3 }, { "eb", 3 },
        { "f#", 6 }, { "gb", 6 }, { "g#", 8 }, { "ab", 8 },
        { "a#", 10 }, { "bb", 10 },
        { "do#", 1 }, { "fa#", 6 }, { "sol#", 8 },
        { "c", 0 }, { "d", 2 }, { "e", 4 }, { "f", 5 }
    }};
    static constexpr std::array<std::pair<const char*, int>, 4> naturalLetters {{
        { "g", 7 }, { "a", 9 }, { "b", 11 }, { "sol", 7 }
    }};

    bool foundExplicitKey = false;
    int chosenKey = -1;

    auto searchKey = [&](const char* name, int idx)
    {
        const juce::String n(name);
        if (matchTokenOrPhrase(norm, (juce::String("in ") + n).toRawUTF8())
            || matchTokenOrPhrase(norm, (juce::String("em ") + n).toRawUTF8())
            || matchTokenOrPhrase(norm, (juce::String("key ") + n).toRawUTF8())
            || matchTokenOrPhrase(norm, (juce::String("tom ") + n).toRawUTF8())
            || matchTokenOrPhrase(norm, (n + " minor").toRawUTF8())
            || matchTokenOrPhrase(norm, (n + " major").toRawUTF8())
            || matchTokenOrPhrase(norm, (n + " menor").toRawUTF8())
            || matchTokenOrPhrase(norm, (n + " maior").toRawUTF8())
            || matchTokenOrPhrase(norm, (n + "m").toRawUTF8())
            || matchTokenOrPhrase(norm, (n + " maj").toRawUTF8())
            || matchTokenOrPhrase(norm, (n + " min").toRawUTF8()))
        {
            chosenKey = idx;
            foundExplicitKey = true;
        }
    };

    for (const auto& kv : keyMap)
        if (! foundExplicitKey) searchKey(kv.first, kv.second);
    for (const auto& kv : naturalLetters)
        if (! foundExplicitKey) searchKey(kv.first, kv.second);

    if (foundExplicitKey && chosenKey >= 0)
    {
        setP(pid::tuneOn, 1.0f);
        setP(pid::tuneKey, static_cast<float>(chosenKey));

        int sc = 2; // Minor default when musical key given
        if      (hitAny(norm, { "harmonic minor", "menor harmonica", "harmonica" })) sc = 3;
        else if (hitAny(norm, { "melodic minor", "menor melodica" }))                 sc = 4;
        else if (hitAny(norm, { "pentatonic major", "pentatonica maior" }))          sc = 5;
        else if (hitAny(norm, { "pentatonic", "pentatonica" }))                      sc = 6;
        else if (hitAny(norm, { "blues" }))                                          sc = 7;
        else if (hitAny(norm, { "dorian", "dorico" }))                               sc = 8;
        else if (hitAny(norm, { "mixolydian", "mixolidio" }))                        sc = 9;
        else if (hitAny(norm, { "major", "maior", "maj" }))                          sc = 1;
        else if (hitAny(norm, { "chromatic", "cromatica", "cromatico" }))            sc = 0;

        setP(pid::tuneScale, static_cast<float>(sc));
        const auto& keys = voxcraft::params::keyChoices();
        const auto& scChoices = voxcraft::params::scaleChoices();
        const juce::String scName = scChoices[static_cast<size_t>(std::clamp(sc, 0, 10))];
        notes.push_back(voxcraft::u8(isPt ? "Tonalidade em " : "Key set to ")
                        + juce::String(keys[static_cast<size_t>(chosenKey)]) + " " + scName);
    }
    else if (matchedFull && profile.hasSignal && profile.keyConfidence > 0.38f)
    {
        setP(pid::tuneKey, static_cast<float>(std::clamp(profile.detectedKey, 0, 11)));
        setP(pid::tuneScale, static_cast<float>(std::clamp(profile.detectedScale, 1, 2)));
        const auto& keys = voxcraft::params::keyChoices();
        notes.push_back(voxcraft::u8(isPt ? "Tom detetado automaticamente: " : "Auto-matched detected key: ")
                        + juce::String(keys[static_cast<size_t>(std::clamp(profile.detectedKey, 0, 11))])
                        + (profile.detectedScale == 1 ? " Maj" : " Min"));
    }
}

void compensateForVoice(const VocalProfile& prof,
                        std::map<juce::String, float>& changes,
                        const juce::AudioProcessorValueTreeState& apvts,
                        std::vector<juce::String>& notes,
                        bool isPt)
{
    if (! prof.hasSignal)
        return;

    auto cur = [&](const char* id) -> float
    {
        if (changes.count(id)) return changes[id];
        if (auto* raw = apvts.getRawParameterValue(id)) return raw->load();
        return 0.0f;
    };
    auto bump = [&](const char* id, float delta)
    {
        if (const auto* s = voxcraft::params::findSpec(id))
            changes[id] = voxcraft::params::clampSpecValue(*s, cur(id) + delta);
    };

    if (prof.recommendedVoiceType > 0)
        changes[pid::tuneVoiceType] = static_cast<float>(std::clamp(prof.recommendedVoiceType, 1, 3));

    if (prof.vibratoDepthCents > 32.0f)
    {
        bump(pid::tuneVibrato, 14.0f);
        bump(pid::tuneFlexTune, 10.0f);
    }

    if (prof.sibilanceDb > -4.5f)
    {
        changes[pid::cleanupOn] = 1.0f;
        changes[pid::deesserFocus] = std::clamp(prof.sibilancePeakHz, 4200.0f, 10000.0f);
        bump(pid::deesserAmount, 18.0f);
        notes.push_back(voxcraft::u8(isPt ? "De-Esser afinado para os teus 'S' aos " : "De-Esser aimed at your S's @ ")
                        + juce::String(static_cast<int>(prof.sibilancePeakHz)) + " Hz");
    }

    if (prof.lowBoomDb > 4.5f || prof.subRumbleDb > -3.0f)
    {
        changes[pid::toneOn] = 1.0f;
        const float maxSafeLowCut = (prof.minF0Hz > 55.0f) ? std::max(70.0f, prof.minF0Hz * 0.80f) : 145.0f;
        const float nextCut = std::min(maxSafeLowCut, cur(pid::eqLowCut) + 22.0f);
        if (const auto* s = voxcraft::params::findSpec(pid::eqLowCut))
            changes[pid::eqLowCut] = voxcraft::params::clampSpecValue(*s, nextCut);
        bump(pid::eqLowGain, -2.0f);
        notes.push_back(voxcraft::u8(isPt ? "Limpeza de excesso de graves na tua grava\xc3\xa7\xc3\xa3o" : "Cleaned excess low-end boom from your mic"));
    }
    else if (prof.lowBoomDb < -4.5f)
    {
        changes[pid::toneOn] = 1.0f;
        bump(pid::eqLowCut, -12.0f);
        bump(pid::eqLowGain, 2.0f);
        bump(pid::tapeAmount, 10.0f);
        notes.push_back(voxcraft::u8(isPt ? "Corpo extra para encorpar voz fina" : "Added low-mid warmth for thin mic balance"));
    }

    if (prof.mudDb > 2.8f)
    {
        const float mudHz = std::clamp(prof.mudPeakHz, 220.0f, 520.0f);
        changes[pid::toneOn] = 1.0f;
        changes[pid::eqMidFreq] = mudHz;
        changes[pid::eqMidQ] = 1.6f;
        changes[pid::eqMidGain] = -2.6f;
        notes.push_back(voxcraft::u8(isPt ? "Corte cir\xc3\xba" "rgico de resson\xc3\xa2ncia aos " : "Tamed boxy resonance @ ")
                        + juce::String(static_cast<int>(mudHz)) + " Hz");
    }
    else if (prof.nasalDb > 2.2f)
    {
        const float nasHz = std::clamp(prof.nasalPeakHz, 750.0f, 1450.0f);
        changes[pid::toneOn] = 1.0f;
        changes[pid::eqMidFreq] = nasHz;
        changes[pid::eqMidQ] = 1.9f;
        changes[pid::eqMidGain] = -2.2f;
        notes.push_back(voxcraft::u8(isPt ? "Suavizado pico nasal aos " : "Tamed nasal resonance @ ")
                        + juce::String(static_cast<int>(nasHz)) + " Hz");
    }
    else if (prof.harshDb > 1.8f)
    {
        const float harshHz = std::clamp(prof.harshPeakHz, 2800.0f, 5200.0f);
        changes[pid::toneOn] = 1.0f;
        changes[pid::eqMidFreq] = harshHz;
        changes[pid::eqMidQ] = 1.8f;
        changes[pid::eqMidGain] = -2.0f;
        notes.push_back(voxcraft::u8(isPt ? "Alisada dureza vocal aos " : "Smoothed harsh resonance @ ")
                        + juce::String(static_cast<int>(harshHz)) + " Hz");
    }

    if (prof.presenceDb < -6.0f && prof.airDb < -11.0f)
    {
        changes[pid::toneOn] = 1.0f;
        bump(pid::eqHighGain, 1.8f);
        bump(pid::eqAir, 14.0f);
        notes.push_back(voxcraft::u8(isPt ? "Brilho de compensa\xc3\xa7\xc3\xa3o para voz escura" : "Added air & presence to open dark mic"));
    }

    if (prof.dynamicSpreadDb > 6.5f || prof.crestFactorDb > 14.0f)
    {
        changes[pid::dynamicsOn] = 1.0f;
        bump(pid::compAmount, 12.0f);
        bump(pid::glueAmount, 12.0f);
    }

    if ((prof.noiseFloorDb > -52.0f && prof.noiseFloorDb < -15.0f) || prof.snrDb < 28.0f)
    {
        changes[pid::cleanupOn] = 1.0f;
        changes[pid::gateThreshold] = std::clamp(prof.noiseFloorDb + 6.5f, -72.0f, -20.0f);
        bump(pid::gateAmount, 22.0f);
        notes.push_back(voxcraft::u8(isPt ? "Gate calibrado acima do ru\xc3\xad" "do da sala" : "Gate tuned just above your room noise floor"));
    }
}

bool applyIncrementalTweaks(const juce::String& norm,
                            const std::function<float(const char*)>& currentVal,
                            const std::function<void(const char*, float)>& setP,
                            const std::function<void(const char*, float)>& deltaP,
                            const VocalProfile& profile,
                            std::vector<juce::String>& notes,
                            bool isPt)
{
    bool any = false;

    // Explicit Live / Studio Mode Switch ONLY if user asks!
    if (hitAny(norm, { "modo live", "live mode", "modo direto", "baixa latencia" }))
    {
        setP(pid::tuneMode, 0.0f);
        notes.push_back(voxcraft::u8(isPt ? "Motor alterado para LIVE (baixa lat\xc3\xaancia)" : "Switched Tune engine to LIVE low-latency"));
        any = true;
    }
    else if (hitAny(norm, { "modo studio", "studio mode", "alta qualidade", "maxima qualidade" }))
    {
        setP(pid::tuneMode, 1.0f);
        notes.push_back(voxcraft::u8(isPt ? "Motor alterado para STUDIO HQ (qualidade m\xc3\xa1xima)" : "Switched Tune engine to STUDIO HQ"));
        any = true;
    }

    // Spatial Single-Ear / Panning ("só de um lado do ouvido", "left ear", "right ear", "centrar")
    if (hitAny(norm, { "ouvido esquerdo", "lado esquerdo", "so na esquerda", "so esquerdo", "left ear", "left only", "hard left", "pan left" }))
    {
        setP(pid::globalPan, -100.0f);
        notes.push_back(voxcraft::u8(isPt ? "Pan posicionado 100% no ouvido esquerdo" : "Panned 100% to Left Ear only"));
        any = true;
    }
    else if (hitAny(norm, { "ouvido direito", "lado direito", "so na direita", "so direito", "right ear", "right only", "hard right", "pan right" }))
    {
        setP(pid::globalPan, 100.0f);
        notes.push_back(voxcraft::u8(isPt ? "Pan posicionado 100% no ouvido direito" : "Panned 100% to Right Ear only"));
        any = true;
    }
    else if (hitAny(norm, { "um pouco esquerda", "pocket esquerdo", "pan 70 left", "left pocket" }))
    {
        setP(pid::globalPan, -75.0f);
        notes.push_back(voxcraft::u8(isPt ? "Pan posicionado no lado esquerdo (-75%)" : "Panned to Left pocket (-75%)"));
        any = true;
    }
    else if (hitAny(norm, { "um pouco direita", "pocket direito", "pan 70 right", "right pocket" }))
    {
        setP(pid::globalPan, 75.0f);
        notes.push_back(voxcraft::u8(isPt ? "Pan posicionado no lado direito (+75%)" : "Panned to Right pocket (+75%)"));
        any = true;
    }
    else if (hitAny(norm, { "centrar", "no centro", "center pan", "centra" }))
    {
        setP(pid::globalPan, 0.0f);
        notes.push_back(voxcraft::u8(isPt ? "Voz centrada (Pan C)" : "Centered vocal pan"));
        any = true;
    }

    // Sibilance / Harshness fixes
    if (hitAny(norm, { "less harsh", "too harsh", "s's hurt", "sibilance", "sibilancia", "menos sibilancia", "muito estridente", "meno s", "suavizar agudos", "tira esses", "ess" }))
    {
        setP(pid::cleanupOn, 1.0f);
        deltaP(pid::deesserAmount, 22.0f);
        if (profile.hasSignal && profile.sibilancePeakHz > 4200.0f)
            setP(pid::deesserFocus, profile.sibilancePeakHz);
        deltaP(pid::eqAir, -12.0f);
        deltaP(pid::eqHighGain, -1.2f);
        notes.push_back(voxcraft::u8(isPt ? "Reduzida a sibil\xc3\xa2ncia e dureza nos agudos" : "Softened sibilance and harsh highs"));
        any = true;
    }

    // Brightness / Air / Presence
    if (hitAny(norm, { "mais brilho", "mais ar", "mais presenca", "brighter", "more air", "more presence", "muito escuro", "too dark", "muffled", "abafado" }))
    {
        setP(pid::toneOn, 1.0f);
        deltaP(pid::eqHighGain, 1.8f);
        deltaP(pid::eqAir, 14.0f);
        deltaP(pid::exciterAmount, 10.0f);
        notes.push_back(voxcraft::u8(isPt ? "Mais brilho e ar nos agudos" : "Added bright presence and air"));
        any = true;
    }

    // Mud / Boominess cuts
    if (hitAny(norm, { "menos graves", "tira graves", "muddy", "boomy", "lama", "muito grave", "less bass", "less mud", "less low" }))
    {
        setP(pid::toneOn, 1.0f);
        deltaP(pid::eqLowCut, 24.0f);
        deltaP(pid::eqLowGain, -2.5f);
        notes.push_back(voxcraft::u8(isPt ? "Limpos os graves e m\xc3\xa9" "dios-graves em excesso" : "Cut low-end rumble and mud"));
        any = true;
    }

    // Warmth
    if (hitAny(norm, { "mais quente", "warmer", "more warmth", "mais corpo", "thin voice", "voz fina" }))
    {
        setP(pid::toneOn, 1.0f);
        setP(pid::dynamicsOn, 1.0f);
        deltaP(pid::eqLowGain, 2.0f);
        deltaP(pid::tapeAmount, 14.0f);
        notes.push_back(voxcraft::u8(isPt ? "Adicionado calor e corpo anal\xc3\xb3gico" : "Added low-mid body and tape warmth"));
        any = true;
    }

    // Breaths / Room noise
    if (hitAny(norm, { "breaths", "respiracao", "respiracoes", "noise", "ruido", "eco da sala", "room noise", "tira o ruido" }))
    {
        setP(pid::cleanupOn, 1.0f);
        deltaP(pid::gateThreshold, 8.0f);
        deltaP(pid::gateAmount, 22.0f);
        notes.push_back(voxcraft::u8(isPt ? "Gate ajustado para cortar ru\xc3\xad" "do e respira\xc3\xa7\xc3\xb5" "es" : "Raised gate to clean breaths and room noise"));
        any = true;
    }

    // Reverb adjustments
    if (hitAny(norm, { "sem reverb", "seco", "completely dry", "no reverb", "tira o reverb" }))
    {
        setP(pid::reverbMix, 0.0f);
        setP(pid::delayOn, 0.0f);
        notes.push_back(voxcraft::u8(isPt ? "Voz seca (reverb e delay desligados)" : "Dry vocal with reverb & delay off"));
        any = true;
    }
    else if (hitAny(norm, { "menos reverb", "less reverb", "muito reverb", "too wet", "too much reverb" }))
    {
        setP(pid::spaceOn, 1.0f);
        deltaP(pid::reverbMix, -10.0f);
        deltaP(pid::spaceDuck, 15.0f);
        notes.push_back(voxcraft::u8(isPt ? "Reverb reduzido com mais ducking para clareza" : "Pulled back reverb mix for tighter focus"));
        any = true;
    }
    else if (hitAny(norm, { "mais reverb", "mais eco", "more reverb", "more space", "more echo", "more delay" }))
    {
        setP(pid::spaceOn, 1.0f);
        deltaP(pid::reverbMix, 9.0f);
        setP(pid::delayOn, 1.0f);
        deltaP(pid::delayMix, 6.0f);
        notes.push_back(voxcraft::u8(isPt ? "Mais reverb e ambi\xc3\xaancia espacial" : "Expanded reverb and stereo delay space"));
        any = true;
    }

    // Natural Auto-Tune / Formant strength
    if (hitAny(norm, { "mais autotune", "mais auto-tune", "hard tune", "harder tune", "more tune", "afina mais", "mais afinado" }))
    {
        setP(pid::tuneOn, 1.0f);
        deltaP(pid::tuneRetuneSpeed, 28.0f);
        deltaP(pid::tuneHumanize, -18.0f);
        deltaP(pid::tuneFlexTune, -14.0f);
        deltaP(pid::tuneAmount, 12.0f);
        notes.push_back(voxcraft::u8(isPt ? "Afina\xc3\xa7\xc3\xa3o refor\xc3\xa7" "ada" : "Increased pitch retune speed"));
        any = true;
    }
    else if (hitAny(norm, { "menos autotune", "menos auto-tune", "mais natural", "natural tune", "less tune", "soft tune", "tira autotune", "menos robotico" }))
    {
        setP(pid::tuneOn, 1.0f);
        deltaP(pid::tuneRetuneSpeed, -24.0f);
        deltaP(pid::tuneHumanize, 22.0f);
        deltaP(pid::tuneFlexTune, 18.0f);
        deltaP(pid::tuneVibrato, 18.0f);
        notes.push_back(voxcraft::u8(isPt ? "Afina\xc3\xa7\xc3\xa3o mais humana, suave e org\xc3\xa2nica" : "Softened pitch correction with Humanize & Flex-Tune"));
        any = true;
    }

    if (hitAny(norm, { "mais humano", "humanize", "flex tune", "mais vibrato", "preserve vibrato" }))
    {
        setP(pid::tuneOn, 1.0f);
        deltaP(pid::tuneHumanize, 24.0f);
        deltaP(pid::tuneFlexTune, 20.0f);
        deltaP(pid::tuneVibrato, 20.0f);
        notes.push_back(voxcraft::u8(isPt ? "Humanize, Flex-Tune e Vibrato natural refor\xc3\xa7" "ados" : "Boosted Humanize, Flex-Tune & Natural Vibrato"));
        any = true;
    }

    if (hitAny(norm, { "voz mais grossa", "formant baixo", "deep formant", "deeper voice", "menos esquilo" }))
    {
        setP(pid::tuneOn, 1.0f);
        deltaP(pid::tuneFormant, -2.5f);
        notes.push_back(voxcraft::u8(isPt ? "Formante ajustado para voz mais grave (-2.5 st)" : "Lowered vocal formant for deeper chest tone"));
        any = true;
    }
    else if (hitAny(norm, { "voz mais fina", "formant alto", "higher formant", "brighter formant" }))
    {
        setP(pid::tuneOn, 1.0f);
        deltaP(pid::tuneFormant, 2.0f);
        notes.push_back(voxcraft::u8(isPt ? "Formante elevado (+2.0 st)" : "Raised vocal formant (+2.0 st)"));
        any = true;
    }

    // Compression / Punch / Aggressiveness
    if (hitAny(norm, { "mais compressao", "mais punch", "mais agressivo", "more punch", "in your face", "consistent", "nivelado" }))
    {
        setP(pid::dynamicsOn, 1.0f);
        deltaP(pid::compAmount, 16.0f);
        deltaP(pid::glueAmount, 12.0f);
        notes.push_back(voxcraft::u8(isPt ? "Compress\xc3\xa3o e presen\xc3\xa7" "a refor\xc3\xa7" "adas" : "Boosted compression & forward punch"));
        any = true;
    }

    // Phone / Lo-Fi / Distortion / Chorus / Widener FX toggles
    if (hitAny(norm, { "phone", "telefone", "radio", "megaphone" }))
    {
        setP(pid::fxOn, 1.0f);
        setP(pid::fx1Type, 10.0f); // Phone
        setP(pid::fx1Amount, 82.0f);
        notes.push_back(voxcraft::u8(isPt ? "Efeito de telefone ativado no FX 1" : "Activated crisp Phone band-pass FX"));
        any = true;
    }
    if (hitAny(norm, { "lofi", "lo-fi", "vinyl", "cassette" }))
    {
        setP(pid::fxOn, 1.0f);
        setP(pid::fx1Type, 9.0f); // Lo-Fi Tape
        setP(pid::fx1Amount, 60.0f);
        notes.push_back(voxcraft::u8(isPt ? "Textura Lo-Fi Tape ativada no FX 1" : "Activated Lo-Fi Tape FX"));
        any = true;
    }
    if (hitAny(norm, { "distortion", "distorcao", "overdrive", "saturado", "rasgado" }))
    {
        setP(pid::fxOn, 1.0f);
        setP(pid::fx1Type, 6.0f); // Distortion
        setP(pid::fx1Amount, 42.0f);
        notes.push_back(voxcraft::u8(isPt ? "Distor\xc3\xa7\xc3\xa3o anal\xc3\xb3gica nivelada no FX 1" : "Activated level-matched Distortion FX"));
        any = true;
    }
    if (hitAny(norm, { "widener", "wider", "mais largo", "estereo" }))
    {
        setP(pid::fxOn, 1.0f);
        if (currentVal(pid::fx1Type) < 0.5f)
        {
            setP(pid::fx1Type, 1.0f);
            setP(pid::fx1Amount, 36.0f);
        }
        else
        {
            setP(pid::fx2Type, 1.0f);
            setP(pid::fx2Amount, 36.0f);
        }
        notes.push_back(voxcraft::u8(isPt ? "Largura est\xc3\xa9reo alargada (mono-safe)" : "Expanded mono-safe stereo width"));
        any = true;
    }

    juce::ignoreUnused(currentVal);
    return any;
}

} // namespace

AIMixResult LocalMixEngine::process(const juce::String& request,
                                   const VocalProfile& profile,
                                   const juce::AudioProcessorValueTreeState& apvts)
{
    AIMixResult res;
    res.success = true;
    res.usedCloud = false;
    res.providerLabel = "Offline Smart Engine";

    const juce::String norm = normalizeAscii(request);
    const bool isPt = detectPortuguese(norm);

    auto currentVal = [&](const char* paramId) -> float
    {
        if (res.parameterChanges.count(paramId))
            return res.parameterChanges[paramId];
        if (auto* p = apvts.getRawParameterValue(paramId))
            return p->load();
        if (const auto* spec = voxcraft::params::findSpec(paramId))
            return spec->defaultVal;
        return 0.0f;
    };

    auto setParam = [&](const char* paramId, float val)
    {
        if (const auto* spec = voxcraft::params::findSpec(paramId))
            res.parameterChanges[paramId] = voxcraft::params::clampSpecValue(*spec, val);
    };

    auto deltaParam = [&](const char* paramId, float delta)
    {
        setParam(paramId, currentVal(paramId) + delta);
    };

    std::vector<juce::String> notes;
    juce::String matchedDisplayName;

    // Longest-alias-first scan across 40+ curated signature archetypes + genre/role templates
    const auto& db = getArtistDatabase();
    int bestAliasLen = 0;
    const ArtistSignature* bestSig = nullptr;

    for (const auto& sig : db)
    {
        for (const char* alias : sig.aliases)
        {
            const int len = static_cast<int>(normalizeAscii(alias).trim().length());
            if (len > bestAliasLen && matchTokenOrPhrase(norm, alias))
            {
                bestAliasLen = len;
                bestSig = &sig;
            }
        }
    }

    bool matchedFull = false;
    if (bestSig != nullptr)
    {
        matchedFull = true;
        matchedDisplayName = voxcraft::u8(bestSig->displayName);
        resetToCleanTemplate(setParam);
        for (const auto& ov : bestSig->overrides)
            setParam(ov.first, ov.second);
        notes.push_back(voxcraft::u8(isPt ? bestSig->replyPt : bestSig->replyEn));
    }
    else if (hitAny(norm, { "r&b", "rnb", "soul", "warm", "quente", "sedoso", "silky" }) && ! hitAny(norm, { "mais quente", "more warmth" }))
    {
        matchedFull = true;
        matchedDisplayName = "Warm R&B";
        resetToCleanTemplate(setParam);
        setParam(pid::tuneScale, 2.0f); setParam(pid::tuneRetuneSpeed, 42.0f);
        setParam(pid::tuneHumanize, 48.0f); setParam(pid::tuneFlexTune, 34.0f); setParam(pid::tuneVibrato, 66.0f); setParam(pid::tuneAmount, 86.0f);
        setParam(pid::eqCharacter, 3.0f); setParam(pid::eqLowCut, 84.0f); setParam(pid::eqLowGain, 1.2f);
        setParam(pid::eqHighGain, 1.6f); setParam(pid::eqAir, 24.0f);
        setParam(pid::compCharacter, 1.0f); setParam(pid::compAmount, 50.0f); setParam(pid::glueAmount, 34.0f); setParam(pid::tapeAmount, 28.0f);
        setParam(pid::reverbType, 8.0f); setParam(pid::reverbMix, 21.0f); setParam(pid::reverbTime, 2.1f); setParam(pid::reverbTone, -18.0f);
        setParam(pid::delayOn, 1.0f); setParam(pid::delaySyncDiv, 3.0f); setParam(pid::delayMix, 12.0f);
        notes.push_back(voxcraft::u8(isPt ? "Cadeia R&B quente e sedosa com Chamber e calor de fita." : "Silky warm R&B chain with Chamber & Tape sheen."));
    }
    else if (hitAny(norm, { "trap", "hip-hop", "hip hop", "rap", "melodic trap" }))
    {
        matchedFull = true;
        matchedDisplayName = "Melodic Trap";
        resetToCleanTemplate(setParam);
        setParam(pid::tuneScale, 2.0f); setParam(pid::tuneRetuneSpeed, 80.0f);
        setParam(pid::tuneHumanize, 16.0f); setParam(pid::tuneFlexTune, 12.0f); setParam(pid::tuneVibrato, 28.0f); setParam(pid::tuneAmount, 96.0f);
        setParam(pid::eqCharacter, 1.0f); setParam(pid::eqLowCut, 100.0f); setParam(pid::eqLowGain, -1.2f);
        setParam(pid::eqMidFreq, 2500.0f); setParam(pid::eqMidGain, 1.8f); setParam(pid::eqHighGain, 2.2f); setParam(pid::eqAir, 26.0f);
        setParam(pid::compCharacter, 0.0f); setParam(pid::compAmount, 62.0f); setParam(pid::glueAmount, 36.0f);
        setParam(pid::reverbType, 2.0f); setParam(pid::reverbMix, 20.0f); setParam(pid::reverbTime, 2.2f); setParam(pid::reverbTone, -18.0f);
        setParam(pid::delayOn, 1.0f); setParam(pid::delaySyncDiv, 3.0f); setParam(pid::delayMix, 13.0f);
        notes.push_back(voxcraft::u8(isPt ? "Cadeia Melodic Trap moderna com punch e Dark Hall controlado." : "Modern Melodic Trap chain with crisp punch & Dark Hall."));
    }
    else if (hitAny(norm, { "pop", "radio", "mainstream", "moderno", "limpo", "clean" }) && ! hitAny(norm, { "limpa", "clean breaths" }))
    {
        matchedFull = true;
        matchedDisplayName = "Modern Radio Pop";
        resetToCleanTemplate(setParam);
        setParam(pid::tuneRetuneSpeed, 34.0f);
        setParam(pid::tuneHumanize, 52.0f); setParam(pid::tuneFlexTune, 36.0f); setParam(pid::tuneVibrato, 70.0f); setParam(pid::tuneAmount, 84.0f);
        setParam(pid::eqCharacter, 6.0f); setParam(pid::eqLowCut, 96.0f); setParam(pid::eqHighGain, 2.2f); setParam(pid::eqAir, 32.0f);
        setParam(pid::compCharacter, 0.0f); setParam(pid::compAmount, 54.0f); setParam(pid::glueAmount, 34.0f);
        setParam(pid::reverbType, 1.0f); setParam(pid::reverbMix, 17.0f); setParam(pid::reverbTime, 1.6f);
        setParam(pid::fxOn, 1.0f); setParam(pid::fx1Type, 1.0f); setParam(pid::fx1Amount, 18.0f);
        notes.push_back(voxcraft::u8(isPt ? "Cadeia Pop moderna de est\xc3\xba" "dio: brilho polido, Short Plate e largura sutil." : "Modern radio-ready Pop chain with Short Plate & air."));
    }

    if (matchedFull)
        compensateForVoice(profile, res.parameterChanges, apvts, notes, isPt);

    applyKeyAndScale(norm, profile, matchedFull, setParam, notes, isPt);
    applyIncrementalTweaks(norm, currentVal, setParam, deltaParam, profile, notes, isPt);

    // Ensure Master Bypass is off whenever user asks for a mix (unless they explicitly asked to bypass)
    if (! res.parameterChanges.empty() && ! hitAny(norm, { "bypass", "desligar plugin" }))
        setParam(pid::masterBypass, 0.0f);

    if (res.parameterChanges.empty())
    {
        matchedFull = true;
        matchedDisplayName = isPt ? "Mix Pro Adaptado" : "Tailored Pro Mix";
        resetToCleanTemplate(setParam);
        compensateForVoice(profile, res.parameterChanges, apvts, notes, isPt);
        applyKeyAndScale(norm, profile, true, setParam, notes, isPt);
        notes.push_back(voxcraft::u8(isPt ? "Cadeia vocal profissional calibrada para a tua voz." : "Balanced pro vocal chain tailored to your voice."));
    }

    // Build temporary preset name
    if (matchedDisplayName.isNotEmpty())
        res.suggestedPresetName = "AI: " + matchedDisplayName;
    else
        res.suggestedPresetName = MixPromptBuilder::buildPromptPresetName(request);

    juce::String reply;
    for (size_t i = 0; i < notes.size(); ++i)
    {
        if (i > 0) reply << " ";
        reply << notes[i];
        if (! notes[i].endsWithChar('.'))
            reply << ".";
    }

    if (! profile.hasSignal)
    {
        reply << (isPt
            ? voxcraft::u8("\n(Dica: clica em 'Analisar Voz (5s)' e carrega Play para calibrar exatamente ao teu microfone!)")
            : "\n(Tip: click 'Analyze Voice (5s)' and press Play to calibrate precisely to your voice!)");
    }

    res.replyText = reply;
    return res;
}

} // namespace voxcraft::ai
