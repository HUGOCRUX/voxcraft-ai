#include "LocalMixEngine.h"
#include "../Settings/Localization.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace pid = voxcraft::params::ids;

namespace voxcraft::ai
{

namespace
{

enum class PromptLang { Pt = 0, En, Es, Fr, De, It };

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
    // Map Latin/PT/ES/FR/DE/IT accented characters to plain ASCII for rock-solid matching
    static const std::array<std::pair<const char*, const char*>, 36> reps {{
        { "\xc3\xa1", "a" }, { "\xc3\xa0", "a" }, { "\xc3\xa2", "a" }, { "\xc3\xa3", "a" }, { "\xc3\xa4", "a" },
        { "\xc3\xa9", "e" }, { "\xc3\xa8", "e" }, { "\xc3\xaa", "e" }, { "\xc3\xab", "e" },
        { "\xc3\xad", "i" }, { "\xc3\xac", "i" }, { "\xc3\xae", "i" }, { "\xc3\xaf", "i" },
        { "\xc3\xb3", "o" }, { "\xc3\xb2", "o" }, { "\xc3\xb4", "o" }, { "\xc3\xb5", "o" }, { "\xc3\xb6", "o" },
        { "\xc3\xba", "u" }, { "\xc3\xb9", "u" }, { "\xc3\xbb", "u" }, { "\xc3\xbc", "u" },
        { "\xc3\xa7", "c" }, { "\xc3\xb1", "n" }, { "\xc4\x93", "e" }, { "\xc5\x8d", "o" }, { "\xc3\x9f", "ss" },
        { "\xe2\x80\x99", "'" }, { "\xe2\x80\x98", "'" }, { "\xe2\x80\x9c", "\"" }, { "\xe2\x80\x9d", "\"" },
        { "\xc3\x81", "a" }, { "\xc3\x89", "e" }, { "\xc3\x8d", "i" }, { "\xc3\x93", "o" }, { "\xc3\x9a", "u" }
    }};
    for (const auto& r : reps)
        s = s.replace(juce::String::fromUTF8(r.first), r.second);
    return s;
}

bool isWordChar(juce::juce_wchar c) noexcept
{
    return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '#';
}

bool findTokenSpan(const juce::String& hay, const char* needleC, int& outStart, int& outEnd)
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
        {
            outStart = idx;
            outEnd = endIdx;
            return true;
        }
        start = idx + 1;
    }
}

bool matchTokenOrPhrase(const juce::String& hay, const char* needleC)
{
    int s = 0, e = 0;
    return findTokenSpan(hay, needleC, s, e);
}

bool hitAny(const juce::String& hay, std::initializer_list<const char*> terms)
{
    for (const char* t : terms)
        if (matchTokenOrPhrase(hay, t))
            return true;
    return false;
}

int damerauDistance(const juce::String& a, const juce::String& b)
{
    const int n = a.length();
    const int m = b.length();
    if (n == 0) return m;
    if (m == 0) return n;
    if (std::abs(n - m) > 3) return std::abs(n - m);

    std::vector<int> prev2(static_cast<size_t>(m + 1), 0);
    std::vector<int> prev(static_cast<size_t>(m + 1), 0);
    std::vector<int> cur(static_cast<size_t>(m + 1), 0);

    for (int j = 0; j <= m; ++j)
        prev[static_cast<size_t>(j)] = j;

    for (int i = 1; i <= n; ++i)
    {
        cur[0] = i;
        for (int j = 1; j <= m; ++j)
        {
            const int cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
            int d = std::min({
                prev[static_cast<size_t>(j)] + 1,
                cur[static_cast<size_t>(j - 1)] + 1,
                prev[static_cast<size_t>(j - 1)] + cost
            });
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1])
                d = std::min(d, prev2[static_cast<size_t>(j - 2)] + cost);
            cur[static_cast<size_t>(j)] = d;
        }
        prev2 = prev;
        prev = cur;
    }
    return prev[static_cast<size_t>(m)];
}

struct WordToken { juce::String word; int start = 0; int end = 0; };

std::vector<WordToken> tokenizeWords(const juce::String& norm)
{
    std::vector<WordToken> out;
    int i = 0;
    const int len = norm.length();
    while (i < len)
    {
        while (i < len && ! isWordChar(norm[i])) ++i;
        if (i >= len) break;
        const int s = i;
        while (i < len && isWordChar(norm[i])) ++i;
        out.push_back({ norm.substring(s, i), s, i });
    }
    return out;
}

bool isFuzzyStopWord(const juce::String& w)
{
    static const std::array<const char*, 32> stops {{
        "quero", "quiero", "voglio", "menos", "reverb", "delay", "voice", "vocal",
        "estilo", "melhora", "minha", "effect", "phone", "studio", "grave", "agudo",
        "quente", "brilho", "limpo", "suave", "largo", "pouco", "muito", "poco",
        "more", "less", "make", "want", "como", "para", "noise", "vocals"
    }};
    for (const char* s : stops)
        if (w == s) return true;
    return false;
}

bool fuzzyMatchAlias(const std::vector<WordToken>& words, const char* aliasC,
                     int& outStart, int& outEnd, int& outLen)
{
    const juce::String alias = normalizeAscii(aliasC).trim();
    const int aLen = alias.length();
    if (aLen < 5 || words.empty())
        return false;

    const int maxDist = (aLen >= 8) ? 2 : 1;
    int bestDist = 999;
    int bestS = 0, bestE = 0;

    for (size_t i = 0; i < words.size(); ++i)
    {
        for (size_t span = 1; span <= 3 && (i + span) <= words.size(); ++span)
        {
            if (span == 1 && isFuzzyStopWord(words[i].word))
                continue;

            juce::String cand;
            for (size_t k = 0; k < span; ++k)
            {
                if (k > 0) cand << " ";
                cand << words[i + k].word;
            }
            if (std::abs(cand.length() - aLen) > maxDist)
                continue;
            const int d = damerauDistance(cand, alias);
            if (d <= maxDist && d < bestDist)
            {
                bestDist = d;
                bestS = words[i].start;
                bestE = words[i + span - 1].end;
            }
        }
    }

    if (bestDist <= maxDist)
    {
        outStart = bestS;
        outEnd = bestE;
        outLen = std::max(1, aLen - bestDist * 2);
        return true;
    }
    return false;
}

PromptLang detectPromptLanguage(const juce::String& norm)
{
    if (hitAny(norm, { "quiero", "mas reverb", "menos graves", "oido", "izquierdo", "derecho", "mejora mi voz", "sin reverb", "afinar mas", "afinacion", "brillo en la voz", "eco en" }))
        return PromptLang::Es;
    if (hitAny(norm, { "je veux", "plus de", "moins de", "oreille", "gauche", "droite", "ameliorer ma voix", "ma voix", "effet telephone", "sans reverb" }))
        return PromptLang::Fr;
    if (hitAny(norm, { "ich will", "mehr hall", "weniger", "stimme", "linkes ohr", "rechtes ohr", "mehr glanz", "ohne hall", "auto tune starker" }))
        return PromptLang::De;
    if (hitAny(norm, { "voglio", "piu riverbero", "meno", "orecchio", "sinistro", "destro", "la mia voce", "effetto telefono", "senza riverbero" }))
        return PromptLang::It;
    if (hitAny(norm, {
        "quero", "estilo", "voz", "vocal", "vocais", "mais", "menos", "com", "sem",
        "menor", "maior", "ouvido", "esquerdo", "direito", "lado", "afinacao", "afinar",
        "brilho", "agudos", "graves", "sibilancia", "respiracao", "eco", "efeito",
        "telefone", "fundo", "harmonia", "coro", "mistura", "tira", "mete", "coloca",
        "pouco", "muito", "limpo", "agressivo", "suave", "analise", "analisa", "melhora", "melhorar"
    }))
        return PromptLang::Pt;
    if (hitAny(norm, { "i want", "make my", "less reverb", "more reverb", "left ear", "right ear", "fix my", "vocal", "voice", "brighter", "warmer", "less harsh" }))
        return PromptLang::En;

    switch (voxcraft::i18n::getActiveLanguage())
    {
        case 0: case 1: return PromptLang::Pt;
        case 3:         return PromptLang::Es;
        case 4:         return PromptLang::Fr;
        case 5:         return PromptLang::De;
        case 6:         return PromptLang::It;
        default:        return PromptLang::En;
    }
}

juce::String localizedReply(PromptLang lang, const char* pt, const char* en,
                            const char* es = nullptr, const char* fr = nullptr,
                            const char* de = nullptr, const char* it = nullptr)
{
    switch (lang)
    {
        case PromptLang::Pt: return voxcraft::u8(pt);
        case PromptLang::Es: return voxcraft::u8(es ? es : en);
        case PromptLang::Fr: return voxcraft::u8(fr ? fr : en);
        case PromptLang::De: return voxcraft::u8(de ? de : en);
        case PromptLang::It: return voxcraft::u8(it ? it : en);
        case PromptLang::En:
        default:             return voxcraft::u8(en);
    }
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
    setP(pid::tuneAmount, 100.0f);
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
    setP(pid::delayDuck, 45.0f);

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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 68.0f}, {pid::tuneFlexTune, 52.0f}, {pid::tuneVibrato, 84.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 52.0f}, {pid::tuneFlexTune, 36.0f}, {pid::tuneVibrato, 68.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 34.0f}, {pid::tuneFlexTune, 24.0f}, {pid::tuneVibrato, 50.0f}, { pid::tuneAmount, 100.0f },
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
                {pid::tuneHumanize, 16.0f}, {pid::tuneFlexTune, 10.0f}, {pid::tuneVibrato, 26.0f}, { pid::tuneAmount, 100.0f },
                { pid::eqCharacter, 4.0f }, { pid::eqLowCut, 180.0f }, { pid::eqHighCut, 12000.0f },
                { pid::eqMidFreq, 2000.0f }, { pid::eqMidGain, 1.6f }, { pid::eqAir, 12.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 62.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 32.0f }, { pid::reverbTime, 3.2f }, { pid::reverbTone, -20.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 24.0f }, { pid::delayFeedback, 46.0f },
                { pid::spaceDuck, 30.0f }, { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 38.0f }
            }
        },
        {
            "JVKE - Golden Hour",
            { "jvke golden hour", "golden hour", "jvke", "this is what falling in love feels like", "jvke pop" },
            "Cadeia JVKE Golden Hour: EQ Clarity brilhante (+34% ar), Sparkle reverb cintilante, shimmer +1 Oct suave, delay 1/4 pontuado e Silk/Punch limpo.",
            "JVKE Golden Hour chain: luminous Clarity EQ, 34% Air, shimmering Sparkle reverb, subtle +1 Oct shimmer layer, dotted 1/4 delay & Silk sheen.",
            {
                { pid::tuneScale, 1.0f }, { pid::tuneRetuneSpeed, 38.0f }, { pid::tuneHumanize, 52.0f }, { pid::tuneFlexTune, 34.0f }, { pid::tuneVibrato, 70.0f }, { pid::tuneAmount, 100.0f },
                { pid::tuneBendOctave, 2.0f }, { pid::tuneBendFormant, 1.0f }, { pid::tuneBendMix, 16.0f },
                { pid::deesserAmount, 40.0f }, { pid::eqCharacter, 2.0f }, { pid::eqLowCut, 92.0f }, { pid::eqHighGain, 2.5f }, { pid::eqAir, 34.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 56.0f }, { pid::glueAmount, 36.0f }, { pid::exciterAmount, 22.0f },
                { pid::reverbType, 6.0f }, { pid::reverbMix, 28.0f }, { pid::reverbTime, 2.8f }, { pid::spaceDuck, 52.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 4.0f }, { pid::delayMix, 15.0f }, { pid::delayFeedback, 34.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 24.0f }
            }
        },
        {
            "Bryant Barnes",
            { "bryant barnes", "i'd rather pretend", "rather pretend", "nocturnal r&b" },
            "Cadeia Bryant Barnes: R&B noturno aveludado, EQ Classic quente (cut 15.8kHz), compress\xc3\xa3o Silk + Tape 28%, Dark Hall profundo e Chorus sutil.",
            "Bryant Barnes chain: velvety late-night piano R&B, Classic warm EQ, Silk comp + 28% Tape, Dark Hall & subtle stereo Chorus.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 40.0f }, { pid::tuneHumanize, 54.0f }, { pid::tuneFlexTune, 36.0f }, { pid::tuneVibrato, 74.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 36.0f }, { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 76.0f }, { pid::eqHighCut, 15800.0f }, { pid::eqLowGain, 1.4f }, { pid::eqHighGain, 1.0f }, { pid::eqAir, 18.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 50.0f }, { pid::glueAmount, 34.0f }, { pid::tapeAmount, 28.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 26.0f }, { pid::reverbTime, 2.7f }, { pid::reverbTone, -28.0f }, { pid::spaceDuck, 46.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 12.0f }, { pid::delayTone, -42.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 18.0f }
            }
        },
        {
            "d4vd Indie",
            { "d4vd", "romantic homicide", "here with me d4vd" },
            "Cadeia d4vd Indie: timbre lo-fi escuro (13.2kHz), EQ Tube, Lo-Fi Tape 32% e Dark Hall espa\xc3\xa7oso.",
            "d4vd Indie chain: moody lo-fi intimacy with Tube EQ, 32% Lo-Fi Tape texture & spacious Dark Hall.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 30.0f }, { pid::tuneHumanize, 62.0f }, { pid::tuneFlexTune, 42.0f }, { pid::tuneVibrato, 76.0f }, { pid::tuneAmount, 100.0f },
                { pid::eqCharacter, 5.0f }, { pid::eqLowCut, 98.0f }, { pid::eqHighCut, 13200.0f }, { pid::eqMidFreq, 1300.0f }, { pid::eqMidGain, 1.4f },
                { pid::compCharacter, 3.0f }, { pid::compAmount, 54.0f }, { pid::tapeAmount, 34.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 33.0f }, { pid::reverbTime, 3.2f }, { pid::reverbTone, -32.0f }, { pid::spaceDuck, 45.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 9.0f }, { pid::fx1Amount, 32.0f }
            }
        },
        {
            "sombr Alt-Indie",
            { "sombr", "undressed sombr", "back to friends sombr" },
            "Cadeia sombr Alt-Indie: brilho emotivo Uptown, Chamber expansivo e Widener subtil.",
            "sombr Alt-Indie chain: emotional alternative sheen with Uptown EQ, Punch comp & Chamber space.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 26.0f }, { pid::tuneHumanize, 64.0f }, { pid::tuneFlexTune, 46.0f }, { pid::tuneVibrato, 80.0f }, { pid::tuneAmount, 100.0f },
                { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 88.0f }, { pid::eqHighGain, 1.8f }, { pid::eqAir, 24.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 52.0f }, { pid::glueAmount, 36.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 24.0f }, { pid::reverbTime, 2.3f }, { pid::spaceDuck, 44.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 22.0f }
            }
        },
        {
            "Laufey Jazz",
            { "laufey", "from the start laufey", "jazz bossa" },
            "Cadeia Laufey Jazz: calor anal\xc3\xb3gico Tube + Tape 30%, din\xc3\xa2mica org\xc3\xa2nica e afina\xc3\xa7\xc3\xa3o ultra-natural (10%).",
            "Laufey Jazz chain: warm smoky Tube EQ + 30% Tape, organic compression & subtle 10% pitch polish.",
            {
                { pid::tuneScale, 1.0f }, { pid::tuneRetuneSpeed, 10.0f }, { pid::tuneHumanize, 82.0f }, { pid::tuneFlexTune, 64.0f }, { pid::tuneVibrato, 92.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 30.0f }, { pid::eqCharacter, 5.0f }, { pid::eqLowCut, 74.0f }, { pid::eqHighCut, 15400.0f }, { pid::eqLowGain, 1.6f }, { pid::eqHighGain, 0.8f },
                { pid::compCharacter, 3.0f }, { pid::compAmount, 34.0f }, { pid::tapeAmount, 30.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 18.0f }, { pid::reverbTime, 1.7f }, { pid::reverbTone, -22.0f }
            }
        },
        {
            "Chappell Roan",
            { "chappell roan", "pink pony club", "good luck babe" },
            "Cadeia Chappell Roan: synth-pop teatral vibrante com EQ Uptown, Glue + Bright Hall + delay 1/8.",
            "Chappell Roan chain: vibrant theatrical synth-pop with Uptown sheen, Silk + Glue & Bright Hall.",
            {
                { pid::tuneScale, 1.0f }, { pid::tuneRetuneSpeed, 28.0f }, { pid::tuneHumanize, 58.0f }, { pid::tuneFlexTune, 42.0f }, { pid::tuneVibrato, 78.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 42.0f }, { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 98.0f }, { pid::eqHighGain, 2.6f }, { pid::eqAir, 36.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 56.0f }, { pid::glueAmount, 40.0f },
                { pid::reverbType, 7.0f }, { pid::reverbMix, 23.0f }, { pid::reverbTime, 2.1f }, { pid::spaceDuck, 46.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 6.0f }, { pid::delayMix, 14.0f }
            }
        },
        {
            "ROSALIA Motomami",
            { "rosalia", "motomami", "saoko" },
            "Cadeia ROSAL\xc3\x8d" "A Motomami: recorte cir\xc3\xbargico na frente com FET + Clarity EQ, Short Plate e Widener.",
            "ROSALIA Motomami chain: ultra-forward surgical pop bite with Clarity EQ, FET & Short Plate.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 46.0f }, { pid::tuneHumanize, 42.0f }, { pid::tuneFlexTune, 28.0f }, { pid::tuneVibrato, 64.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 44.0f }, { pid::eqCharacter, 2.0f }, { pid::eqLowCut, 104.0f }, { pid::eqMidFreq, 2700.0f }, { pid::eqMidGain, 1.8f }, { pid::eqHighGain, 2.4f }, { pid::eqAir, 30.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 64.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 15.0f }, { pid::reverbTime, 1.3f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 22.0f }
            }
        },
        {
            "Feid Melodic",
            { "feid", "ferxxo", "luna feid" },
            "Cadeia Feid Medallo: urbano melódico polido (66% tune), Punch + Plate + delay 1/8.",
            "Feid Medallo chain: polished melodic urbano vocal with Punch comp, Plate & 1/8 sync delay.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 66.0f }, { pid::tuneHumanize, 28.0f }, { pid::tuneFlexTune, 18.0f }, { pid::tuneVibrato, 42.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 40.0f }, { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 98.0f }, { pid::eqHighGain, 2.2f }, { pid::eqAir, 28.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 62.0f }, { pid::glueAmount, 36.0f },
                { pid::reverbType, 5.0f }, { pid::reverbMix, 19.0f }, { pid::reverbTime, 1.7f }, { pid::spaceDuck, 50.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 6.0f }, { pid::delayMix, 15.0f }
            }
        },
        {
            "Myles Smith",
            { "myles smith", "stargazing" },
            "Cadeia Myles Smith: voz folk-pop ac\xc3\xbastica quente, Clear Hall espa\xc3\xa7oso e afina\xc3\xa7\xc3\xa3o suave.",
            "Myles Smith chain: warm acoustic folk-pop belt with Natural EQ, Glue & Clear Hall.",
            {
                { pid::tuneScale, 1.0f }, { pid::tuneRetuneSpeed, 22.0f }, { pid::tuneHumanize, 68.0f }, { pid::tuneFlexTune, 50.0f }, { pid::tuneVibrato, 82.0f }, { pid::tuneAmount, 100.0f },
                { pid::eqCharacter, 0.0f }, { pid::eqLowCut, 80.0f }, { pid::eqLowGain, 1.0f }, { pid::eqHighGain, 1.8f }, { pid::eqAir, 22.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 48.0f }, { pid::glueAmount, 36.0f },
                { pid::reverbType, 9.0f }, { pid::reverbMix, 22.0f }, { pid::reverbTime, 2.4f }, { pid::spaceDuck, 45.0f }
            }
        },
        {
            "Gigi Perez",
            { "gigi perez", "sailor song" },
            "Cadeia Gigi Perez: folk intimista org\xc3\xa2nico, fita suave e Chamber quente.",
            "Gigi Perez chain: intimate acoustic folk warmth with Smooth comp, Tape & Chamber.",
            {
                { pid::tuneScale, 1.0f }, { pid::tuneRetuneSpeed, 16.0f }, { pid::tuneHumanize, 74.0f }, { pid::tuneFlexTune, 56.0f }, { pid::tuneVibrato, 86.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 34.0f }, { pid::eqCharacter, 0.0f }, { pid::eqLowCut, 82.0f }, { pid::eqLowGain, 0.8f }, { pid::eqHighGain, 1.4f }, { pid::eqAir, 18.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 44.0f }, { pid::tapeAmount, 22.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 22.0f }, { pid::reverbTime, 2.1f }
            }
        },
        {
            "Teto / WIU BR",
            { "teto", "wiu", "trap br" },
            "Cadeia Teto / WIU: trap melódico brasileiro com tune firme (76%), Dark Hall e delay 1/8.",
            "Teto / WIU chain: crisp melodic Brazilian trap with 76% tune, Dense comp & Dark Hall.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 76.0f }, { pid::tuneHumanize, 20.0f }, { pid::tuneFlexTune, 14.0f }, { pid::tuneVibrato, 34.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 42.0f }, { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 98.0f }, { pid::eqHighGain, 2.4f }, { pid::eqAir, 28.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 64.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 21.0f }, { pid::reverbTime, 2.1f }, { pid::spaceDuck, 46.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 6.0f }, { pid::delayMix, 15.0f }
            }
        },
        {
            "Ninho / Gims FR",
            { "ninho", "gims", "rap fr" },
            "Cadeia Ninho / Gims: voz francesa na frente com Clarity/Modern EQ, Dense comp e eco 1/8.",
            "Ninho / Gims chain: forward polished French rap-pop vocal with Dense comp & 1/8 delay.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 60.0f }, { pid::tuneHumanize, 34.0f }, { pid::tuneFlexTune, 24.0f }, { pid::tuneVibrato, 48.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 40.0f }, { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 96.0f }, { pid::eqMidFreq, 2500.0f }, { pid::eqMidGain, 1.5f }, { pid::eqHighGain, 2.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 64.0f }, { pid::glueAmount, 34.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 16.0f }, { pid::reverbTime, 1.4f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 6.0f }, { pid::delayMix, 13.0f }
            }
        },
        {
            "The Weeknd 2011 (H.O.B.)",
            { "weeknd 2011", "the weeknd 2011", "house of balloons", "trilogy weeknd", "trilogy" },
            "Era The Weeknd 2011 (House Of Balloons): ambiente escuro hipn\xc3\xb3tico, Dark Hall 34%, delay 1/4 + Chorus e fita.",
            "The Weeknd 2011 (House Of Balloons) era: moody hazy cave with 34% Dark Hall, 1/4 delay, Chorus & Tape.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 34.0f }, { pid::tuneHumanize, 52.0f }, { pid::tuneFlexTune, 36.0f }, { pid::tuneVibrato, 68.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 36.0f }, { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 86.0f }, { pid::eqHighCut, 15200.0f }, { pid::eqLowGain, 1.2f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 52.0f }, { pid::tapeAmount, 32.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 34.0f }, { pid::reverbTime, 3.6f }, { pid::reverbTone, -30.0f }, { pid::spaceDuck, 46.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 20.0f }, { pid::delayFeedback, 38.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 24.0f }
            }
        },
        {
            "The Weeknd 2016 (Starboy)",
            { "weeknd 2016", "the weeknd 2016", "starboy" },
            "Era The Weeknd 2016 (Starboy): brilho pop-trap cir\xc3\xbargico Uptown, Punch comp, Short Plate e Widener.",
            "The Weeknd 2016 (Starboy) era: razor-crisp pop sheen with Uptown EQ, Punch comp & Short Plate.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 48.0f }, { pid::tuneHumanize, 44.0f }, { pid::tuneFlexTune, 28.0f }, { pid::tuneVibrato, 60.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 42.0f }, { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 98.0f }, { pid::eqHighGain, 2.6f }, { pid::eqAir, 32.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 62.0f }, { pid::glueAmount, 38.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 17.0f }, { pid::reverbTime, 1.6f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 22.0f }
            }
        },
        {
            "Drake 2011 (Take Care)",
            { "drake 2011", "take care", "40 underwater" },
            "Era Drake 2011 (Take Care): corte agudos submerso 8.8kHz, calor anal\xc3\xb3gico Tube + Tape e Dark Hall quente.",
            "Drake 2011 (Take Care) era: iconic 8.8kHz underwater low-pass, warm Tube + Tape & Dark Hall.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 40.0f }, { pid::tuneHumanize, 50.0f }, { pid::tuneFlexTune, 34.0f }, { pid::tuneVibrato, 64.0f }, { pid::tuneAmount, 100.0f },
                { pid::eqCharacter, 5.0f }, { pid::eqLowCut, 76.0f }, { pid::eqHighCut, 8800.0f }, { pid::eqLowGain, 2.0f }, { pid::eqHighGain, -2.5f },
                { pid::compCharacter, 3.0f }, { pid::compAmount, 54.0f }, { pid::tapeAmount, 32.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 28.0f }, { pid::reverbTime, 2.8f }, { pid::reverbTone, -45.0f }, { pid::spaceDuck, 44.0f }
            }
        },
        {
            "Drake 2015 (Dry Punch)",
            { "drake 2015", "iyrtitl", "if you're reading this" },
            "Era Drake 2015: ataque seco na cara (Dense comp, Ambiance 9%) e calor de v\xc3\xa1lvula discreto.",
            "Drake 2015 era: dry in-your-face rap punch with Dense comp, minimal Ambiance & Analog Warmth.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 22.0f }, { pid::tuneHumanize, 56.0f }, { pid::tuneFlexTune, 38.0f }, { pid::tuneVibrato, 68.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 36.0f }, { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 92.0f }, { pid::eqLowGain, 1.0f }, { pid::eqMidFreq, 2400.0f }, { pid::eqMidGain, 1.5f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 66.0f }, { pid::glueAmount, 36.0f },
                { pid::reverbType, 12.0f }, { pid::reverbMix, 9.0f }, { pid::reverbTime, 0.8f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 7.0f }, { pid::fx1Amount, 20.0f }
            }
        },
        {
            "Travis Scott 2015 (Rodeo)",
            { "travis scott 2015", "travis 2015", "rodeo" },
            "Era Travis Scott 2015 (Rodeo): hard-tune 88%, mordida saturada Tube Drive, Dark Hall e eco 1/4.",
            "Travis Scott 2015 (Rodeo) era: gritty 88% auto-tune bite, Tube Drive saturation & Dark Hall.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 88.0f }, { pid::tuneHumanize, 12.0f }, { pid::tuneFlexTune, 8.0f }, { pid::tuneVibrato, 20.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 38.0f }, { pid::eqCharacter, 7.0f }, { pid::eqLowCut, 96.0f }, { pid::eqMidFreq, 1800.0f }, { pid::eqMidGain, 1.6f }, { pid::eqHighGain, 1.8f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 68.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 24.0f }, { pid::reverbTime, 2.4f }, { pid::reverbTone, -26.0f }, { pid::spaceDuck, 46.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 16.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 8.0f }, { pid::fx1Amount, 24.0f }
            }
        },
        {
            "Travis Scott 2018 (Astroworld)",
            { "travis scott 2018", "travis 2018", "astroworld" },
            "Era Travis Scott 2018 (Astroworld): espa\xc3\xa7o psicad\xc3\xa9lico vasto (33% Dark Hall), Chorus largo e eco 1/4 com ducking.",
            "Travis Scott 2018 (Astroworld) era: vast psychedelic stereo space, Dark Hall, Chorus & 1/4 ducked delay.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 84.0f }, { pid::tuneHumanize, 16.0f }, { pid::tuneFlexTune, 10.0f }, { pid::tuneVibrato, 24.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 40.0f }, { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 92.0f }, { pid::eqLowGain, 1.0f }, { pid::eqHighGain, 1.6f }, { pid::eqAir, 26.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 64.0f }, { pid::tapeAmount, 24.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 33.0f }, { pid::reverbTime, 3.2f }, { pid::reverbTone, -28.0f }, { pid::spaceDuck, 50.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 18.0f }, { pid::delayFeedback, 38.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 26.0f }, { pid::fx2Type, 1.0f }, { pid::fx2Amount, 22.0f }
            }
        },
        {
            "Kanye West 2008 (808s)",
            { "kanye 2008", "808s", "heartbreak", "808s & heartbreak" },
            "Era Kanye West 2008 (808s): hard-tune ic\xc3\xb3nico (92%), EQ Clean cristalino, Digital reverb e eco 1/4.",
            "Kanye West 2008 (808s) era: iconic 92% minimal hard-tune over cold Clean EQ & Digital Hall.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 92.0f }, { pid::tuneHumanize, 8.0f }, { pid::tuneFlexTune, 5.0f }, { pid::tuneVibrato, 14.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 36.0f }, { pid::eqCharacter, 4.0f }, { pid::eqLowCut, 90.0f }, { pid::eqHighGain, 1.6f }, { pid::eqAir, 18.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 60.0f },
                { pid::reverbType, 3.0f }, { pid::reverbMix, 28.0f }, { pid::reverbTime, 2.7f }, { pid::spaceDuck, 44.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 14.0f }
            }
        },
        {
            "Billie Eilish 2024 (HMHAS)",
            { "billie 2024", "billie eilish 2024", "hmhas", "hit me hard and soft", "birds of a feather" },
            "Era Billie Eilish 2024: Chamber cinematogr\xc3\xa1" "fico envolvente, calor intimo e afina\xc3\xa7\xc3\xa3o transparente.",
            "Billie Eilish 2024 era: lush cinematic Chamber sweep with intimate chest weight & transparent tune.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 18.0f }, { pid::tuneHumanize, 74.0f }, { pid::tuneFlexTune, 54.0f }, { pid::tuneVibrato, 86.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 42.0f }, { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 76.0f }, { pid::eqLowGain, 1.4f }, { pid::eqAir, 26.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 48.0f }, { pid::glueAmount, 36.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 30.0f }, { pid::reverbTime, 3.0f }, { pid::spaceDuck, 46.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 20.0f }
            }
        },
        {
            "Taylor Swift 2020 (Folklore)",
            { "taylor 2020", "folklore", "evermore", "taylor swift folklore" },
            "Era Taylor Swift 2020 (Folklore): timbre de madeira ac\xc3\xbastico intimista, fita suave e Room org\xc3\xa2nico.",
            "Taylor Swift 2020 (Folklore) era: close wood-room storytelling with Natural EQ, Tape & soft Room.",
            {
                { pid::tuneScale, 1.0f }, { pid::tuneRetuneSpeed, 14.0f }, { pid::tuneHumanize, 76.0f }, { pid::tuneFlexTune, 58.0f }, { pid::tuneVibrato, 86.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 34.0f }, { pid::eqCharacter, 0.0f }, { pid::eqLowCut, 82.0f }, { pid::eqHighCut, 16500.0f }, { pid::eqLowGain, 1.0f }, { pid::eqHighGain, 1.2f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 42.0f }, { pid::tapeAmount, 22.0f },
                { pid::reverbType, 4.0f }, { pid::reverbMix, 16.0f }, { pid::reverbTime, 1.5f }
            }
        },
        // ================= V5.0 NEW ARTISTS, ERAS & ARTIST BGVs =================
        {
            "The Neighbourhood",
            { "the neighbourhood", "neighbourhood", "nbhd", "jesse rutherford", "sweater weather", "daddy issues", "softcore" },
            "Cadeia The Neighbourhood: voz indie melancólica dark com Chamber cavernoso, fita vintage e brilho aveludado.",
            "The Neighbourhood chain: brooding dark indie tone with moody Chamber depth, vintage tape warmth & Chorus sheen.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 24.0f }, { pid::tuneHumanize, 64.0f }, { pid::tuneFlexTune, 46.0f }, { pid::tuneVibrato, 78.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 36.0f }, { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 86.0f }, { pid::eqLowGain, 1.5f }, { pid::eqMidFreq, 1300.0f }, { pid::eqMidGain, -1.2f }, { pid::eqHighGain, 1.2f }, { pid::eqAir, 18.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 52.0f }, { pid::glueAmount, 34.0f }, { pid::tapeAmount, 32.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 28.0f }, { pid::reverbTime, 2.8f }, { pid::reverbTone, -24.0f }, { pid::spaceDuck, 46.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 4.0f }, { pid::delayMix, 14.0f }, { pid::delayDuck, 52.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 24.0f }, { pid::inputGain, 1.2f }, { pid::outputGain, -0.4f }
            }
        },
        {
            "The Neighbourhood 2013 (Sweater Weather)",
            { "sweater weather", "neighbourhood 2013", "the neighbourhood 2013", "i love you era" },
            "Era The Neighbourhood 2013: batida indie R&B sombria, Low-Pass vintage, Hall profundo e largura estéreo envolvente.",
            "The Neighbourhood 2013 Sweater Weather era: dark moody Chamber sweep, soft high shelf & wide stereo haze.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 22.0f }, { pid::tuneHumanize, 66.0f }, { pid::tuneFlexTune, 48.0f }, { pid::tuneVibrato, 80.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 34.0f }, { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 82.0f }, { pid::eqHighCut, 15800.0f }, { pid::eqLowGain, 1.8f }, { pid::eqAir, 14.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 50.0f }, { pid::tapeAmount, 36.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 30.0f }, { pid::reverbTime, 3.0f }, { pid::reverbTone, -30.0f }, { pid::spaceDuck, 48.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 15.0f }, { pid::delayDuck, 54.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 9.0f }, { pid::fx1Amount, 22.0f }, { pid::inputGain, 1.2f }, { pid::outputGain, -0.4f }
            }
        },
        {
            "Michael Jackson",
            { "michael jackson", "mj", "king of pop", "thriller", "billie jean", "smooth criminal", "beat it" },
            "Cadeia Michael Jackson: articulação percussiva nos 2.8 kHz, punch 1176 cristalino, Short Plate e brilho 80s analógico.",
            "Michael Jackson vocal chain: percussive 2.8 kHz articulation, fast FET pop punch, crisp Plate & 80s analog gleam.",
            {
                { pid::tuneRetuneSpeed, 16.0f }, { pid::tuneHumanize, 74.0f }, { pid::tuneFlexTune, 56.0f }, { pid::tuneVibrato, 88.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 42.0f }, { pid::deesserFocus, 7400.0f }, { pid::eqCharacter, 4.0f }, { pid::eqLowCut, 100.0f }, { pid::eqMidFreq, 2800.0f }, { pid::eqMidGain, 2.8f }, { pid::eqHighGain, 2.4f }, { pid::eqAir, 32.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 62.0f }, { pid::glueAmount, 42.0f }, { pid::tapeAmount, 24.0f }, { pid::exciterAmount, 22.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 16.0f }, { pid::reverbTime, 1.4f }, { pid::spaceDuck, 52.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 11.0f }, { pid::delayMix, 11.0f }, { pid::delayDuck, 56.0f },
                { pid::inputGain, 1.4f }, { pid::outputGain, -0.4f }
            }
        },
        {
            "Michael Jackson 1979 (Off The Wall)",
            { "michael jackson 1979", "mj 1979", "off the wall", "rock with you", "dont stop til you get enough" },
            "Era Michael Jackson 1979 (Off The Wall): calor disco vintage, Smooth Opto, consola de fita e Plate dourado.",
            "Michael Jackson 1979 Off The Wall era: warm vintage disco console, silky Opto leveling & golden EMT Plate.",
            {
                { pid::tuneRetuneSpeed, 12.0f }, { pid::tuneHumanize, 78.0f }, { pid::tuneFlexTune, 62.0f }, { pid::tuneVibrato, 90.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 36.0f }, { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 88.0f }, { pid::eqLowGain, 1.4f }, { pid::eqMidFreq, 2400.0f }, { pid::eqMidGain, 1.8f }, { pid::eqHighGain, 2.0f }, { pid::eqAir, 24.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 52.0f }, { pid::tapeAmount, 30.0f },
                { pid::reverbType, 5.0f }, { pid::reverbMix, 18.0f }, { pid::reverbTime, 1.6f }, { pid::spaceDuck, 46.0f },
                { pid::inputGain, 1.2f }, { pid::outputGain, -0.2f }
            }
        },
        {
            "Michael Jackson 1982 (Thriller)",
            { "michael jackson 1982", "mj 1982", "mj thriller", "human nature", "wanna be startin somethin" },
            "Era Michael Jackson 1982 (Thriller): precisão Westlake, médio-agudo estaladiço 3 kHz, Chorus leve e Short Plate.",
            "Michael Jackson 1982 Thriller era: Bruce Swedien Westlake punch, crisp 3 kHz snap, subtle Chorus & Short Plate.",
            {
                { pid::tuneRetuneSpeed, 14.0f }, { pid::tuneHumanize, 76.0f }, { pid::tuneFlexTune, 58.0f }, { pid::tuneVibrato, 88.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 40.0f }, { pid::eqCharacter, 4.0f }, { pid::eqLowCut, 96.0f }, { pid::eqMidFreq, 3000.0f }, { pid::eqMidGain, 2.6f }, { pid::eqHighGain, 2.2f }, { pid::eqAir, 30.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 58.0f }, { pid::glueAmount, 38.0f }, { pid::tapeAmount, 22.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 16.0f }, { pid::reverbTime, 1.3f }, { pid::spaceDuck, 52.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 18.0f }, { pid::inputGain, 1.4f }, { pid::outputGain, -0.3f }
            }
        },
        {
            "Michael Jackson 1987 (Bad)",
            { "michael jackson 1987", "mj 1987", "mj bad", "man in the mirror", "dirty diana", "the way you make me feel" },
            "Era Michael Jackson 1987 (Bad): ataque 80s hi-fi explosivo, FET mordido, Slap delay rítmico e Hall brilhante.",
            "Michael Jackson 1987 Bad era: explosive late-80s hi-fi transient snap, FET aggression & bright Stadium Hall.",
            {
                { pid::tuneRetuneSpeed, 18.0f }, { pid::tuneHumanize, 70.0f }, { pid::tuneFlexTune, 52.0f }, { pid::tuneVibrato, 84.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 44.0f }, { pid::eqCharacter, 2.0f }, { pid::eqLowCut, 104.0f }, { pid::eqMidFreq, 3100.0f }, { pid::eqMidGain, 3.0f }, { pid::eqHighGain, 2.8f }, { pid::eqAir, 34.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 68.0f }, { pid::glueAmount, 44.0f }, { pid::exciterAmount, 26.0f },
                { pid::reverbType, 3.0f }, { pid::reverbMix, 19.0f }, { pid::reverbTime, 1.8f }, { pid::spaceDuck, 54.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 11.0f }, { pid::delayMix, 13.0f }, { pid::delayDuck, 58.0f },
                { pid::inputGain, 1.6f }, { pid::outputGain, -0.6f }
            }
        },
        {
            "Michael Jackson 1991 (Dangerous)",
            { "michael jackson 1991", "mj 1991", "dangerous", "black or white", "remember the time", "jam mj" },
            "Era Michael Jackson 1991 (Dangerous): New Jack Swing ultra frontal, presença cortante 3.4 kHz e largura estéreo.",
            "Michael Jackson 1991 Dangerous era: New Jack Swing forward impact, cutting 3.4 kHz clarity & studio stereo width.",
            {
                { pid::tuneRetuneSpeed, 20.0f }, { pid::tuneHumanize, 68.0f }, { pid::tuneFlexTune, 50.0f }, { pid::tuneVibrato, 82.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 46.0f }, { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 108.0f }, { pid::eqMidFreq, 3400.0f }, { pid::eqMidGain, 2.6f }, { pid::eqHighGain, 2.6f }, { pid::eqAir, 36.0f },
                { pid::compCharacter, 4.0f }, { pid::compAmount, 64.0f }, { pid::glueAmount, 44.0f },
                { pid::reverbType, 5.0f }, { pid::reverbMix, 15.0f }, { pid::reverbTime, 1.4f }, { pid::spaceDuck, 56.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 22.0f }, { pid::inputGain, 1.6f }, { pid::outputGain, -0.6f }
            }
        },
        {
            "Arctic Monkeys",
            { "arctic monkeys", "alex turner", "am era", "do i wanna know", "r u mine", "505" },
            "Cadeia Arctic Monkeys: grave aveludado crooner, Drive de fita analógica, Room de bateria e Slapback vintage.",
            "Arctic Monkeys chain: velvety AM baritone warmth, gritty Tape Drive, organic Room & desert Slapback delay.",
            {
                { pid::tuneRetuneSpeed, 14.0f }, { pid::tuneHumanize, 78.0f }, { pid::tuneFlexTune, 60.0f }, { pid::tuneVibrato, 88.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 32.0f }, { pid::eqCharacter, 7.0f }, { pid::eqLowCut, 80.0f }, { pid::eqLowGain, 2.0f }, { pid::eqMidFreq, 1800.0f }, { pid::eqMidGain, 1.8f }, { pid::eqHighGain, 1.0f }, { pid::eqAir, 12.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 58.0f }, { pid::tapeAmount, 38.0f },
                { pid::reverbType, 4.0f }, { pid::reverbMix, 17.0f }, { pid::reverbTime, 1.3f }, { pid::reverbTone, -22.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 11.0f }, { pid::delayMix, 16.0f }, { pid::delayDuck, 46.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 8.0f }, { pid::fx1Amount, 24.0f }, { pid::inputGain, 1.4f }, { pid::outputGain, -0.4f }
            }
        },
        {
            "PARTYNEXTDOOR",
            { "partynextdoor", "pnd", "party next door", "break from toronto", "recognize" },
            "Cadeia PARTYNEXTDOOR: R&B noturno de Toronto, sub-grave envolvente, afinação fluida e Dark Hall com ducking.",
            "PARTYNEXTDOOR chain: late-night OVO sub-heavy R&B, smooth liquid tune, hazy Dark Hall & 1/4 delay.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 64.0f }, { pid::tuneHumanize, 28.0f }, { pid::tuneFlexTune, 22.0f }, { pid::tuneVibrato, 42.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 40.0f }, { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 82.0f }, { pid::eqLowGain, 1.6f }, { pid::eqHighCut, 15200.0f }, { pid::eqAir, 14.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 56.0f }, { pid::glueAmount, 36.0f }, { pid::tapeAmount, 30.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 27.0f }, { pid::reverbTime, 2.6f }, { pid::reverbTone, -36.0f }, { pid::spaceDuck, 50.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 3.0f }, { pid::delayMix, 16.0f }, { pid::delayDuck, 56.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 20.0f }, { pid::inputGain, 1.2f }, { pid::outputGain, -0.3f }
            }
        },
        {
            "Tame Impala",
            { "tame impala", "kevin parker", "currents", "less i know the better", "let it happen" },
            "Cadeia Tame Impala: psicadelismo synth-pop 70s, Phaser analógico suave, fita saturada e Spring/Plate espacial.",
            "Tame Impala chain: psychedelic synth-pop gleam, swirling Phaser, rich Tape warmth & dreamlike Spring/Hall.",
            {
                { pid::tuneRetuneSpeed, 22.0f }, { pid::tuneHumanize, 66.0f }, { pid::tuneFlexTune, 48.0f }, { pid::tuneVibrato, 78.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 36.0f }, { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 92.0f }, { pid::eqMidFreq, 2000.0f }, { pid::eqMidGain, 1.4f }, { pid::eqHighGain, 1.8f }, { pid::eqAir, 22.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 56.0f }, { pid::tapeAmount, 36.0f },
                { pid::reverbType, 6.0f }, { pid::reverbMix, 26.0f }, { pid::reverbTime, 2.4f }, { pid::spaceDuck, 42.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 4.0f }, { pid::delayMix, 17.0f }, { pid::delayDuck, 48.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 4.0f }, { pid::fx1Amount, 32.0f }, { pid::inputGain, 1.2f }, { pid::outputGain, -0.4f }
            }
        },
        {
            "Noah Kahan",
            { "noah kahan", "stick season", "dial drunk", "northern attitude" },
            "Cadeia Noah Kahan: folk-pop acústico orgânico, médios de madeira naturais, compressão transparente e Room acolhedor.",
            "Noah Kahan chain: heartfelt folk-pop storytelling with natural woody mids, transparent Smooth leveling & cozy Room.",
            {
                { pid::tuneScale, 1.0f }, { pid::tuneRetuneSpeed, 16.0f }, { pid::tuneHumanize, 74.0f }, { pid::tuneFlexTune, 58.0f }, { pid::tuneVibrato, 86.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 34.0f }, { pid::eqCharacter, 0.0f }, { pid::eqLowCut, 84.0f }, { pid::eqLowGain, 1.2f }, { pid::eqHighGain, 1.6f }, { pid::eqAir, 20.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 46.0f }, { pid::tapeAmount, 22.0f },
                { pid::reverbType, 4.0f }, { pid::reverbMix, 18.0f }, { pid::reverbTime, 1.6f }, { pid::spaceDuck, 46.0f },
                { pid::inputGain, 1.0f }, { pid::outputGain, 0.0f }
            }
        },
        {
            "Dave (UK)",
            { "dave uk", "santan dave", "sprinter", "starlight dave", "location dave" },
            "Cadeia Dave (UK): clareza narrativa britânica seca e pesada, corpo de peito firme, FET controlado e Room curto.",
            "Dave UK chain: razor-sharp narrative clarity, solid chest weight, controlled FET punch & tight dry studio Room.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 30.0f }, { pid::tuneHumanize, 52.0f }, { pid::tuneFlexTune, 40.0f }, { pid::tuneVibrato, 68.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 42.0f }, { pid::eqCharacter, 4.0f }, { pid::eqLowCut, 86.0f }, { pid::eqLowGain, 1.4f }, { pid::eqMidFreq, 2400.0f }, { pid::eqMidGain, 2.2f }, { pid::eqAir, 22.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 64.0f }, { pid::glueAmount, 40.0f },
                { pid::reverbType, 4.0f }, { pid::reverbMix, 11.0f }, { pid::reverbTime, 1.0f }, { pid::spaceDuck, 56.0f },
                { pid::inputGain, 1.6f }, { pid::outputGain, -0.6f }
            }
        },
        {
            "Daniel Caesar",
            { "daniel caesar", "best part", "get you", "always daniel caesar" },
            "Cadeia Daniel Caesar: soul-gospel intimista aveludado, Silk EQ quente, Opto doce e Chamber espacial orgânico.",
            "Daniel Caesar chain: velvety gospel-soul intimacy with Silk warmth, gentle Opto control & organic Chamber bloom.",
            {
                { pid::tuneRetuneSpeed, 18.0f }, { pid::tuneHumanize, 72.0f }, { pid::tuneFlexTune, 56.0f }, { pid::tuneVibrato, 86.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 36.0f }, { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 78.0f }, { pid::eqLowGain, 1.8f }, { pid::eqHighGain, 1.8f }, { pid::eqAir, 26.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 48.0f }, { pid::tapeAmount, 28.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 23.0f }, { pid::reverbTime, 2.2f }, { pid::spaceDuck, 46.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 1.0f }, { pid::fx1Amount, 20.0f }, { pid::inputGain, 1.0f }, { pid::outputGain, 0.0f }
            }
        },
        {
            "Giveon",
            { "giveon", "heartbreak anniversary", "chicago freestyle" },
            "Cadeia Giveon: barítono R&B profundo e cinematográfico, preservação nos 110 Hz, Opto quente e Shimmer Hall suave.",
            "Giveon chain: rich cinematic baritone R&B, full 110 Hz chest resonance, silky Opto leveling & deep Shimmer/Chamber.",
            {
                { pid::tuneRetuneSpeed, 20.0f }, { pid::tuneHumanize, 70.0f }, { pid::tuneFlexTune, 54.0f }, { pid::tuneVibrato, 84.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 34.0f }, { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 68.0f }, { pid::eqLowGain, 2.4f }, { pid::eqHighGain, 1.6f }, { pid::eqAir, 22.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 50.0f }, { pid::tapeAmount, 26.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 24.0f }, { pid::reverbTime, 2.3f }, { pid::spaceDuck, 48.0f },
                { pid::inputGain, 1.0f }, { pid::outputGain, 0.0f }
            }
        },
        {
            "Kendrick Lamar",
            { "kendrick lamar", "kdot", "not like us", "humble", "dna kendrick", "alright" },
            "Cadeia Kendrick Lamar: rap cirúrgico ultra frontal, corte nos 105 Hz, FET agressivo sem reverb excessivo.",
            "Kendrick Lamar chain: razor-sharp forward rap vocal, tight 105 Hz HPF, punchy FET bite & whisper-dry Room.",
            {
                { pid::tuneOn, 0.0f }, { pid::tuneRetuneSpeed, 12.0f }, { pid::tuneHumanize, 70.0f }, { pid::tuneFlexTune, 52.0f }, { pid::tuneVibrato, 80.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 44.0f }, { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 105.0f }, { pid::eqMidFreq, 2600.0f }, { pid::eqMidGain, 2.8f }, { pid::eqHighGain, 2.0f }, { pid::eqAir, 24.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 70.0f }, { pid::glueAmount, 44.0f }, { pid::tapeAmount, 24.0f },
                { pid::reverbType, 4.0f }, { pid::reverbMix, 8.0f }, { pid::reverbTime, 0.7f }, { pid::spaceDuck, 62.0f },
                { pid::inputGain, 2.0f }, { pid::outputGain, -1.0f }
            }
        },
        {
            "Mac Miller",
            { "mac miller", "swimming", "circles", "self care" },
            "Cadeia Mac Miller: hip-hop soul lo-fi caloroso, analog Tape suave, Short Plate e Chorus sutil de estúdio.",
            "Mac Miller chain: soulful warm lo-fi hip-hop presence, analog Tape glue, gentle Plate & soft stereo Chorus.",
            {
                { pid::tuneRetuneSpeed, 22.0f }, { pid::tuneHumanize, 64.0f }, { pid::tuneFlexTune, 48.0f }, { pid::tuneVibrato, 78.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 36.0f }, { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 84.0f }, { pid::eqLowGain, 1.6f }, { pid::eqHighGain, 1.4f }, { pid::eqAir, 18.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 54.0f }, { pid::tapeAmount, 34.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 18.0f }, { pid::reverbTime, 1.7f }, { pid::spaceDuck, 46.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 16.0f }, { pid::inputGain, 1.2f }, { pid::outputGain, -0.3f }
            }
        },
        {
            "Cigarettes After Sex",
            { "cigarettes after sex", "cas", "apocalypse", "k cigarettes", "sweet cas" },
            "Cadeia Cigarettes After Sex: dream-pop etéreo em Shimmer longo, ar sussurrado suave e largura hipnótica.",
            "Cigarettes After Sex chain: hypnotic monochrome dream-pop, velvet whisper highs, deep Shimmer & soft Ensemble.",
            {
                { pid::tuneRetuneSpeed, 24.0f }, { pid::tuneHumanize, 68.0f }, { pid::tuneFlexTune, 50.0f }, { pid::tuneVibrato, 82.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 46.0f }, { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 84.0f }, { pid::eqLowGain, 1.5f }, { pid::eqHighGain, 1.8f }, { pid::eqAir, 32.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 52.0f }, { pid::tapeAmount, 28.0f },
                { pid::reverbType, 7.0f }, { pid::reverbMix, 34.0f }, { pid::reverbTime, 3.8f }, { pid::reverbTone, -14.0f }, { pid::spaceDuck, 44.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 5.0f }, { pid::fx1Amount, 24.0f }, { pid::inputGain, 1.0f }, { pid::outputGain, -0.2f }
            }
        },
        {
            "Conan Gray",
            { "conan gray", "heather", "maniac conan", "alley rose" },
            "Cadeia Conan Gray: pop alternativo emocional brilhante, 1/8D stereo delay e Hall espaçoso de balada.",
            "Conan Gray chain: emotional alt-pop shine, soaring crisp Plate/Hall, 1/8D throws & melodic pitch polish.",
            {
                { pid::tuneRetuneSpeed, 38.0f }, { pid::tuneHumanize, 46.0f }, { pid::tuneFlexTune, 34.0f }, { pid::tuneVibrato, 66.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 42.0f }, { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 94.0f }, { pid::eqHighGain, 2.4f }, { pid::eqAir, 34.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 56.0f }, { pid::glueAmount, 36.0f },
                { pid::reverbType, 5.0f }, { pid::reverbMix, 23.0f }, { pid::reverbTime, 2.2f }, { pid::spaceDuck, 50.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 7.0f }, { pid::delayMix, 14.0f }, { pid::delayDuck, 52.0f },
                { pid::inputGain, 1.4f }, { pid::outputGain, -0.4f }
            }
        },
        {
            "The Marias",
            { "the marias", "marias", "no one noticed", "carino marias" },
            "Cadeia The Marías: indie-jazz psicadélico íntimo, ar próximo de fita, Chamber quente e Chorus sedoso.",
            "The Marias chain: silky intimate indie-soul breathiness, warm analog Tape, smooth Chamber & subtle Chorus.",
            {
                { pid::tuneRetuneSpeed, 20.0f }, { pid::tuneHumanize, 72.0f }, { pid::tuneFlexTune, 56.0f }, { pid::tuneVibrato, 86.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 44.0f }, { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 82.0f }, { pid::eqLowGain, 1.6f }, { pid::eqHighGain, 1.6f }, { pid::eqAir, 28.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 48.0f }, { pid::tapeAmount, 30.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 24.0f }, { pid::reverbTime, 2.3f }, { pid::reverbTone, -16.0f }, { pid::spaceDuck, 46.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 18.0f }, { pid::inputGain, 1.0f }, { pid::outputGain, -0.2f }
            }
        },
        {
            "Clairo",
            { "clairo", "bags clairo", "sofia clairo", "sexy to someone" },
            "Cadeia Clairo: bedroom-pop doce e quente, fita acolhedora, Room íntimo e presença suave.",
            "Clairo chain: warm intimate bedroom-pop, gentle Tape glow, light Soft-Room & delicate air.",
            {
                { pid::tuneRetuneSpeed, 18.0f }, { pid::tuneHumanize, 74.0f }, { pid::tuneFlexTune, 58.0f }, { pid::tuneVibrato, 88.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 40.0f }, { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 84.0f }, { pid::eqHighCut, 16500.0f }, { pid::eqLowGain, 1.2f }, { pid::eqAir, 20.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 46.0f }, { pid::tapeAmount, 32.0f },
                { pid::reverbType, 4.0f }, { pid::reverbMix, 17.0f }, { pid::reverbTime, 1.4f }, { pid::spaceDuck, 44.0f },
                { pid::inputGain, 1.0f }, { pid::outputGain, 0.0f }
            }
        },
        {
            "Omar Apollo",
            { "omar apollo", "evergreen omar", "dispose of me" },
            "Cadeia Omar Apollo: R&B alt-falsetto brilhante, calor Silk, Chamber aveludado e Chorus cristalino.",
            "Omar Apollo chain: expressive alt-R&B falsetto glow, Silk midrange warmth, lush Chamber & subtle Chorus.",
            {
                { pid::tuneRetuneSpeed, 26.0f }, { pid::tuneHumanize, 64.0f }, { pid::tuneFlexTune, 48.0f }, { pid::tuneVibrato, 80.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 38.0f }, { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 86.0f }, { pid::eqLowGain, 1.4f }, { pid::eqHighGain, 2.0f }, { pid::eqAir, 28.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 52.0f }, { pid::tapeAmount, 24.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 23.0f }, { pid::reverbTime, 2.1f }, { pid::spaceDuck, 48.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 20.0f }, { pid::inputGain, 1.2f }, { pid::outputGain, -0.3f }
            }
        },
        // ---- Additional Artist Eras ----
        {
            "The Weeknd 2020 (After Hours)",
            { "the weeknd 2020", "weeknd 2020", "after hours", "blinding lights", "save your tears" },
            "Era The Weeknd 2020 (After Hours): synthwave 80s neon, Plate cavernoso com Ducking, Chorus analógico e ar cristalino.",
            "The Weeknd 2020 After Hours era: 80s neon synthwave lead, ducked Plate tail, stereo Chorus & laser Air.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 42.0f }, { pid::tuneHumanize, 44.0f }, { pid::tuneFlexTune, 32.0f }, { pid::tuneVibrato, 66.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 42.0f }, { pid::eqCharacter, 6.0f }, { pid::eqLowCut, 96.0f }, { pid::eqHighGain, 2.4f }, { pid::eqAir, 36.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 60.0f }, { pid::glueAmount, 40.0f }, { pid::tapeAmount, 24.0f },
                { pid::reverbType, 5.0f }, { pid::reverbMix, 27.0f }, { pid::reverbTime, 2.6f }, { pid::spaceDuck, 56.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 7.0f }, { pid::delayMix, 16.0f }, { pid::delayDuck, 58.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 24.0f }, { pid::inputGain, 1.4f }, { pid::outputGain, -0.4f }
            }
        },
        {
            "Drake 2011 (Take Care)",
            { "drake 2011", "take care", "marvins room", "headlines" },
            "Era Drake 2011 (Take Care): OVO submerso clássico, agudos filtrados quentes, Dark Hall longo e calor de consola.",
            "Drake 2011 Take Care era: classic underwater OVO low-pass warmth, heavy Opto sustain & deep Dark Hall.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 44.0f }, { pid::tuneHumanize, 42.0f }, { pid::tuneFlexTune, 32.0f }, { pid::tuneVibrato, 62.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 36.0f }, { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 80.0f }, { pid::eqHighCut, 14500.0f }, { pid::eqLowGain, 2.2f }, { pid::eqAir, 12.0f },
                { pid::compCharacter, 1.0f }, { pid::compAmount, 58.0f }, { pid::tapeAmount, 34.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 24.0f }, { pid::reverbTime, 2.4f }, { pid::reverbTone, -36.0f }, { pid::spaceDuck, 50.0f },
                { pid::inputGain, 1.4f }, { pid::outputGain, -0.4f }
            }
        },
        {
            "Kanye West 2008 (808s)",
            { "kanye 2008", "kanye west 2008", "808s", "heartless kanye", "love lockdown" },
            "Era Kanye West 2008 (808s): Auto-Tune icónico duro e robótico (96%), Chamber melancólico e brilho limpo.",
            "Kanye West 2008 808s era: iconic raw robotic hard-tune, stark cold Chamber & clean modern slap.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 96.0f }, { pid::tuneHumanize, 6.0f }, { pid::tuneFlexTune, 4.0f }, { pid::tuneVibrato, 10.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 42.0f }, { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 98.0f }, { pid::eqMidFreq, 2500.0f }, { pid::eqMidGain, 2.0f }, { pid::eqAir, 26.0f },
                { pid::compCharacter, 0.0f }, { pid::compAmount, 62.0f },
                { pid::reverbType, 8.0f }, { pid::reverbMix, 25.0f }, { pid::reverbTime, 2.5f }, { pid::spaceDuck, 46.0f },
                { pid::inputGain, 1.4f }, { pid::outputGain, -0.5f }
            }
        },
        {
            "BGV - The Weeknd Falsetto Cloud",
            { "bgv weeknd", "weeknd backing", "weeknd harmony", "coro weeknd" },
            "BGV Estilo The Weeknd: nuvem estéreo larga em falsete, cortes de presença para dar espaço ao Lead e Shimmer fundo.",
            "The Weeknd style BGV cloud: ultra-wide Ensemble falsetto wash, carved 2.8 kHz pocket & lush ducked Shimmer.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 58.0f }, { pid::tuneHumanize, 32.0f }, { pid::tuneFlexTune, 24.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 48.0f }, { pid::eqCharacter, 3.0f }, { pid::eqLowCut, 180.0f }, { pid::eqMidFreq, 2800.0f }, { pid::eqMidGain, -2.6f }, { pid::eqAir, 24.0f },
                { pid::compCharacter, 2.0f }, { pid::compAmount, 62.0f },
                { pid::reverbType, 7.0f }, { pid::reverbMix, 44.0f }, { pid::reverbTime, 3.4f }, { pid::spaceDuck, 68.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 5.0f }, { pid::fx1Amount, 48.0f }, { pid::fx2Type, 1.0f }, { pid::fx2Amount, 52.0f },
                { pid::inputGain, 0.6f }, { pid::outputGain, -2.5f }
            }
        },
        {
            "BGV - Michael Jackson Tight Stack",
            { "bgv michael jackson", "mj backing", "mj harmony", "coro michael jackson" },
            "BGV Estilo Michael Jackson: coro compacto e cintilante tipo Thriller/Bad, compressão firme e Chorus estéreo preciso.",
            "Michael Jackson style BGV stack: tight sparkling Thriller harmony bed with controlled highs & crisp Ensemble width.",
            {
                { pid::tuneRetuneSpeed, 34.0f }, { pid::tuneHumanize, 46.0f }, { pid::tuneFlexTune, 36.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 50.0f }, { pid::eqCharacter, 4.0f }, { pid::eqLowCut, 165.0f }, { pid::eqMidFreq, 2500.0f }, { pid::eqMidGain, -1.8f }, { pid::eqAir, 32.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 64.0f }, { pid::glueAmount, 48.0f },
                { pid::reverbType, 1.0f }, { pid::reverbMix, 24.0f }, { pid::reverbTime, 1.6f }, { pid::spaceDuck, 56.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 2.0f }, { pid::fx1Amount, 36.0f }, { pid::fx2Type, 1.0f }, { pid::fx2Amount, 44.0f },
                { pid::inputGain, 0.8f }, { pid::outputGain, -2.2f }
            }
        },
        {
            "BGV - Travis Scott Dark Adlibs",
            { "bgv travis", "travis adlibs", "adlib travis scott", "coro travis" },
            "BGV Adlibs Estilo Travis Scott: hard-tune máximo + Phaser espacial + Hall sombrio + Delay ping-pong sincronizado.",
            "Travis Scott Dark Adlibs chain: crisp hard-tune, swirling Phaser, drenched Dark Hall & synced 1/4D throws.",
            {
                { pid::tuneScale, 2.0f }, { pid::tuneRetuneSpeed, 94.0f }, { pid::tuneHumanize, 8.0f }, { pid::tuneFlexTune, 6.0f }, { pid::tuneAmount, 100.0f },
                { pid::deesserAmount, 44.0f }, { pid::eqCharacter, 1.0f }, { pid::eqLowCut, 220.0f }, { pid::eqHighCut, 11500.0f }, { pid::eqMidFreq, 2200.0f }, { pid::eqMidGain, -2.0f },
                { pid::compCharacter, 5.0f }, { pid::compAmount, 68.0f },
                { pid::reverbType, 2.0f }, { pid::reverbMix, 42.0f }, { pid::reverbTime, 3.2f }, { pid::reverbTone, -34.0f }, { pid::spaceDuck, 58.0f },
                { pid::delayOn, 1.0f }, { pid::delaySyncDiv, 4.0f }, { pid::delayMix, 28.0f }, { pid::delayFeedback, 46.0f }, { pid::delayDuck, 64.0f },
                { pid::fxOn, 1.0f }, { pid::fx1Type, 4.0f }, { pid::fx1Amount, 34.0f }, { pid::fx2Type, 1.0f }, { pid::fx2Amount, 46.0f },
                { pid::inputGain, 0.8f }, { pid::outputGain, -2.0f }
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
                      PromptLang lang)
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
            || matchTokenOrPhrase(norm, (juce::String("en ") + n).toRawUTF8())
            || matchTokenOrPhrase(norm, (juce::String("key ") + n).toRawUTF8())
            || matchTokenOrPhrase(norm, (juce::String("tom ") + n).toRawUTF8())
            || matchTokenOrPhrase(norm, (juce::String("tonalidad ") + n).toRawUTF8())
            || matchTokenOrPhrase(norm, (juce::String("tonalite ") + n).toRawUTF8())
            || matchTokenOrPhrase(norm, (juce::String("tonart ") + n).toRawUTF8())
            || matchTokenOrPhrase(norm, (juce::String("tonalita ") + n).toRawUTF8())
            || matchTokenOrPhrase(norm, (n + " minor").toRawUTF8())
            || matchTokenOrPhrase(norm, (n + " major").toRawUTF8())
            || matchTokenOrPhrase(norm, (n + " menor").toRawUTF8())
            || matchTokenOrPhrase(norm, (n + " maior").toRawUTF8())
            || matchTokenOrPhrase(norm, (n + " mayor").toRawUTF8())
            || matchTokenOrPhrase(norm, (n + " mineur").toRawUTF8())
            || matchTokenOrPhrase(norm, (n + " majeur").toRawUTF8())
            || matchTokenOrPhrase(norm, (n + " moll").toRawUTF8())
            || matchTokenOrPhrase(norm, (n + " dur").toRawUTF8())
            || matchTokenOrPhrase(norm, (n + " minore").toRawUTF8())
            || matchTokenOrPhrase(norm, (n + " maggiore").toRawUTF8())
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
        if      (hitAny(norm, { "harmonic minor", "menor harmonica", "menor armonica", "mineur harmonique", "minore armonica", "harmonica", "armonica" })) sc = 3;
        else if (hitAny(norm, { "melodic minor", "menor melodica", "mineur melodique", "minore melodica" }))                                               sc = 4;
        else if (hitAny(norm, { "pentatonic major", "pentatonica maior", "pentatonica mayor", "pentatonique majeur" }))                                    sc = 5;
        else if (hitAny(norm, { "pentatonic", "pentatonica", "pentatonique", "pentatonik" }))                                                              sc = 6;
        else if (hitAny(norm, { "blues" }))                                                                                                                sc = 7;
        else if (hitAny(norm, { "dorian", "dorico", "dorien", "dorisch" }))                                                                                sc = 8;
        else if (hitAny(norm, { "mixolydian", "mixolidio", "mixolydien" }))                                                                                sc = 9;
        else if (hitAny(norm, { "major", "maior", "mayor", "majeur", "maggiore", "dur", "maj" }))                                                          sc = 1;
        else if (hitAny(norm, { "chromatic", "cromatica", "cromatico", "chromatique", "chromatisch" }))                                                    sc = 0;

        setP(pid::tuneScale, static_cast<float>(sc));
        const auto& keys = voxcraft::params::keyChoices();
        const auto& scChoices = voxcraft::params::scaleChoices();
        const juce::String scName = scChoices[static_cast<size_t>(std::clamp(sc, 0, 10))];
        notes.push_back(localizedReply(lang,
            "Tonalidade em ", "Key set to ",
            "Tonalidad en ", "Tonalité en ", "Tonart ", "Tonalità in ")
            + juce::String(keys[static_cast<size_t>(chosenKey)]) + " " + scName);
    }
    else if (matchedFull && profile.hasSignal && profile.keyConfidence > 0.55f)
    {
        const auto& keys = voxcraft::params::keyChoices();
        notes.push_back(localizedReply(lang,
            "Sugestão de tom detetado (não aplicado auto): ", "Suggested key (not auto-applied): ",
            "Tono sugerido (no aplicado auto): ", "Tonalité suggérée (non appliquée auto) : ",
            "Erkannte Tonart (nicht automatisch gesetzt): ", "Tonalità suggerita (non applicata auto): ")
            + juce::String(keys[static_cast<size_t>(std::clamp(profile.detectedKey, 0, 11))])
            + (profile.detectedScale == 1 ? " Maj" : " Min"));
    }
}

void compensateForVoice(const VocalProfile& prof,
                        std::map<juce::String, float>& changes,
                        const juce::AudioProcessorValueTreeState& apvts,
                        std::vector<juce::String>& notes,
                        PromptLang lang)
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

    // Pitch-stability & vibrato-aware Tune calibration
    if (prof.pitchStabilityPct > 0.0f && prof.pitchStabilityPct < 58.0f)
    {
        bump(pid::tuneRetuneSpeed, 8.0f);
        bump(pid::tuneHumanize, -8.0f);
        notes.push_back(localizedReply(lang,
            "Estabilização extra de afinação ajustada à dinâmica vocal",
            "Added gentle pitch stabilization tailored to vocal glide",
            "Estabilización vocal extra ajustada al análisis",
            "Stabilisation douce ajustée à la justesse vocale",
            "Sanfte Tonhöhenstabilisierung an Stimme angepasst",
            "Stabilizzazione intonazione calibrata sulla voce"));
    }
    else if (prof.pitchStabilityPct > 84.0f)
    {
        bump(pid::tuneHumanize, 10.0f);
        bump(pid::tuneFlexTune, 8.0f);
    }

    if (prof.vibratoDepthCents > 32.0f)
    {
        bump(pid::tuneVibrato, 16.0f);
        bump(pid::tuneFlexTune, 12.0f);
    }
    else if (prof.vibratoDepthCents < 12.0f && prof.pitchStabilityPct > 70.0f)
    {
        bump(pid::tuneVibrato, -6.0f);
    }

    if (prof.sibilanceDb > -4.5f)
    {
        changes[pid::cleanupOn] = 1.0f;
        changes[pid::deesserFocus] = std::clamp(prof.sibilancePeakHz, 4200.0f, 10000.0f);
        bump(pid::deesserAmount, 18.0f);
        notes.push_back(localizedReply(lang,
            "De-Esser afinado para os teus 'S' aos ",
            "De-Esser aimed at your S's @ ",
            "De-Esser apuntado a tus 'S' en ",
            "De-Esser calibré sur vos 'S' à ",
            "De-Esser gezielt auf S-Laute bei ",
            "De-Esser calibrato sulle 'S' a ")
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
        notes.push_back(localizedReply(lang,
            "Limpeza de excesso de graves na tua gravação",
            "Cleaned excess low-end boom from your mic",
            "Limpieza de exceso de graves del micrófono",
            "Nettoyage de l'excès de graves du micro",
            "Überschüssiges Bassdröhnen des Mikros gesäubert",
            "Pulizia dell'eccesso di basse frequenze"));
    }
    else if (prof.lowBoomDb < -4.5f)
    {
        changes[pid::toneOn] = 1.0f;
        bump(pid::eqLowCut, -12.0f);
        bump(pid::eqLowGain, 2.0f);
        bump(pid::tapeAmount, 10.0f);
        notes.push_back(localizedReply(lang,
            "Corpo extra para encorpar voz fina",
            "Added low-mid warmth for thin mic balance",
            "Cuerpo extra en medios-graves para voz delgada",
            "Chaleur ajoutée dans le bas-médium",
            "Zusätzliche Wärme für dünne Stimmaufnahme",
            "Corpo extra nei medio-bassi per bilanciare il mic"));
    }

    if (prof.mudDb > 2.8f)
    {
        const float mudHz = std::clamp(prof.mudPeakHz, 220.0f, 520.0f);
        changes[pid::toneOn] = 1.0f;
        changes[pid::eqMidFreq] = mudHz;
        changes[pid::eqMidQ] = 1.6f;
        changes[pid::eqMidGain] = -2.6f;
        notes.push_back(localizedReply(lang,
            "Corte cirúrgico de ressonância aos ",
            "Tamed boxy resonance @ ",
            "Recorte quirúrgico de resonancia a ",
            "Atténuation résonance nasale/sourde à ",
            "Kastige Resonanz gedämpft bei ",
            "Taglio chirurgico di risonanza a ")
            + juce::String(static_cast<int>(mudHz)) + " Hz");
    }
    else if (prof.nasalDb > 2.2f)
    {
        const float nasHz = std::clamp(prof.nasalPeakHz, 750.0f, 1450.0f);
        changes[pid::toneOn] = 1.0f;
        changes[pid::eqMidFreq] = nasHz;
        changes[pid::eqMidQ] = 1.9f;
        changes[pid::eqMidGain] = -2.2f;
        notes.push_back(localizedReply(lang,
            "Suavizado pico nasal aos ",
            "Tamed nasal resonance @ ",
            "Suavizado pico nasal a ",
            "Pic nasal adouci à ",
            "Nasale Resonanz geglättet bei ",
            "Picco nasale attenuato a ")
            + juce::String(static_cast<int>(nasHz)) + " Hz");
    }
    else if (prof.harshDb > 1.8f)
    {
        const float harshHz = std::clamp(prof.harshPeakHz, 2800.0f, 5200.0f);
        changes[pid::toneOn] = 1.0f;
        changes[pid::eqMidFreq] = harshHz;
        changes[pid::eqMidQ] = 1.8f;
        changes[pid::eqMidGain] = -2.0f;
        notes.push_back(localizedReply(lang,
            "Alisada dureza vocal aos ",
            "Smoothed harsh resonance @ ",
            "Suavizada dureza vocal a ",
            "Dureté vocale adoucie à ",
            "Schärfe geglättet bei ",
            "Durezza vocale ammorbidita a ")
            + juce::String(static_cast<int>(harshHz)) + " Hz");
    }

    if (prof.presenceDb < -6.0f && prof.airDb < -11.0f)
    {
        changes[pid::toneOn] = 1.0f;
        bump(pid::eqHighGain, 1.8f);
        bump(pid::eqAir, 14.0f);
        notes.push_back(localizedReply(lang,
            "Brilho de compensação para voz escura",
            "Added air & presence to open dark mic",
            "Brillo compensado para voz oscura",
            "Air et présence ajoutés pour ouvrir la voix",
            "Mehr Brillanz und Luft für dunkle Aufnahme",
            "Aggiunta brillantezza e aria per voce scura"));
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
        notes.push_back(localizedReply(lang,
            "Gate calibrado acima do ruído da sala",
            "Gate tuned just above your room noise floor",
            "Puerta de ruido calibrada sobre el ruido de sala",
            "Gate calibré au-dessus du bruit de fond",
            "Noise-Gate knapp über dem Raumrauschen kalibriert",
            "Gate calibrato sopra il rumore di fondo"));
    }
}

bool applyIncrementalTweaks(const juce::String& norm,
                            const std::function<float(const char*)>& currentVal,
                            const std::function<void(const char*, float)>& setP,
                            const std::function<void(const char*, float)>& deltaP,
                            const VocalProfile& profile,
                            std::vector<juce::String>& notes,
                            PromptLang lang,
                            bool matchedFull)
{
    juce::ignoreUnused(matchedFull);
    bool any = false;

    // Intensity adverb scalar across all 6 languages
    float intensity = 1.0f;
    if (hitAny(norm, { "um pouco", "pouco", "pouquinho", "leve", "sutil", "subtle", "slightly", "a bit", "a little",
                       "un poco", "ligero", "un peu", "leger", "etwas", "ein bisschen", "un po", "leggero" }))
        intensity = 0.55f;
    else if (hitAny(norm, { "muito", "bastante", "extremo", "super", "way more", "a lot", "much more", "heavy",
                            "extreme", "mucho", "beaucoup", "tres", "sehr", "viel", "molto", "estremo" }))
        intensity = 1.55f;

    auto scaledDelta = [&](const char* pidName, float baseDelta)
    {
        deltaP(pidName, baseDelta * intensity);
    };

    // Diagnostic Auto-Fix ("melhora a minha voz" / "fix my vocal" / "auto mix")
    if (hitAny(norm, { "melhora a minha voz", "melhorar a minha voz", "melhora voz", "corrige a minha voz", "corrigir voz",
                       "fix my vocal", "fix my voice", "fix vocal", "improve my voice", "auto mix",
                       "mejora mi voz", "corrige mi voz", "ameliorer ma voix", "corriger ma voix",
                       "stimme verbessern", "migliora la mia voce", "sistema voce" }))
    {
        setP(pid::cleanupOn, 1.0f);
        setP(pid::toneOn, 1.0f);
        setP(pid::dynamicsOn, 1.0f);
        if (profile.hasSignal)
        {
            if (profile.sibilanceDb > -4.5f)
            {
                setP(pid::deesserFocus, std::clamp(profile.sibilancePeakHz, 4200.0f, 10000.0f));
                scaledDelta(pid::deesserAmount, 16.0f);
            }
            if (profile.lowBoomDb > 4.0f)
            {
                scaledDelta(pid::eqLowCut, 20.0f);
                scaledDelta(pid::eqLowGain, -1.8f);
            }
            if (profile.presenceDb < -5.0f)
            {
                scaledDelta(pid::eqHighGain, 1.8f);
                scaledDelta(pid::eqAir, 12.0f);
            }
            scaledDelta(pid::compAmount, 10.0f);
            scaledDelta(pid::glueAmount, 8.0f);
        }
        else
        {
            scaledDelta(pid::deesserAmount, 12.0f);
            scaledDelta(pid::eqAir, 10.0f);
            scaledDelta(pid::compAmount, 10.0f);
            scaledDelta(pid::glueAmount, 8.0f);
        }
        notes.push_back(localizedReply(lang,
            "Auto-Mix diagnóstico aplicado: limpeza, controlo dinâmico e brilho otimizados",
            "Diagnostic Auto-Fix applied: cleaned resonance, tightened dynamics & balanced air",
            "Auto-Mix diagnóstico aplicado: limpieza, dinámica y brillo optimizados",
            "Auto-Mix diagnostique appliqué : nettoyage, dynamique et brillance optimisés",
            "Diagnose-Auto-Mix angewendet: Resonanzen bereinigt und Präsenz ausbalanciert",
            "Auto-Mix diagnostico applicato: pulizia, dinamica e brillantezza bilanciate"));
        any = true;
    }

    // Explicit Live / Studio Mode Switch ONLY if user asks
    if (hitAny(norm, { "modo live", "live mode", "modo direto", "baixa latencia", "low latency", "baja latencia", "basse latence", "niedrige latenz", "bassa latenza" }))
    {
        setP(pid::tuneMode, 0.0f);
        notes.push_back(localizedReply(lang,
            "Motor alterado para LIVE (baixa latência)", "Switched Tune engine to LIVE low-latency",
            "Motor cambiado a LIVE (baja latencia)", "Moteur basculé sur LIVE (basse latence)",
            "Engine auf LIVE (niedrige Latenz) umgestellt", "Motore impostato su LIVE (bassa latenza)"));
        any = true;
    }
    else if (hitAny(norm, { "modo studio", "studio mode", "alta qualidade", "maxima qualidade", "alta calidad", "haute qualite", "hohe qualitat", "alta qualita" }))
    {
        setP(pid::tuneMode, 1.0f);
        notes.push_back(localizedReply(lang,
            "Motor alterado para STUDIO HQ (qualidade máxima)", "Switched Tune engine to STUDIO HQ",
            "Motor cambiado a STUDIO HQ (máxima calidad)", "Moteur basculé sur STUDIO HQ (haute qualité)",
            "Engine auf STUDIO HQ (höchste Qualität) umgestellt", "Motore impostato su STUDIO HQ (alta qualità)"));
        any = true;
    }

    // Spatial Single-Ear / Panning across languages
    if (hitAny(norm, { "ouvido esquerdo", "lado esquerdo", "so na esquerda", "so esquerdo", "left ear", "left only", "hard left", "pan left",
                       "oido izquierdo", "lado izquierdo", "oreille gauche", "cote gauche", "linkes ohr", "links pan", "orecchio sinistro", "solo sinistra" }))
    {
        setP(pid::globalPan, -100.0f);
        notes.push_back(localizedReply(lang,
            "Pan posicionado 100% no ouvido esquerdo", "Panned 100% to Left Ear only",
            "Paneo colocado 100% al oído izquierdo", "Pan positionné à 100% à gauche",
            "Panorama 100% auf das linke Ohr gelegt", "Pan impostato al 100% sull'orecchio sinistro"));
        any = true;
    }
    else if (hitAny(norm, { "ouvido direito", "lado direito", "so na direita", "so direito", "right ear", "right only", "hard right", "pan right",
                            "oido derecho", "lado derecho", "oreille droite", "cote droit", "rechtes ohr", "rechts pan", "orecchio destro", "solo destra" }))
    {
        setP(pid::globalPan, 100.0f);
        notes.push_back(localizedReply(lang,
            "Pan posicionado 100% no ouvido direito", "Panned 100% to Right Ear only",
            "Paneo colocado 100% al oído derecho", "Pan positionné à 100% à droite",
            "Panorama 100% auf das rechte Ohr gelegt", "Pan impostato al 100% sull'orecchio destro"));
        any = true;
    }
    else if (hitAny(norm, { "um pouco esquerda", "pocket esquerdo", "pan 70 left", "left pocket" }))
    {
        setP(pid::globalPan, -75.0f);
        notes.push_back(localizedReply(lang,
            "Pan posicionado no lado esquerdo (-75%)", "Panned to Left pocket (-75%)",
            "Paneo al lado izquierdo (-75%)", "Pan côté gauche (-75%)", "Leicht links gepannt (-75%)", "Pan a sinistra (-75%)"));
        any = true;
    }
    else if (hitAny(norm, { "um pouco direita", "pocket direito", "pan 70 right", "right pocket" }))
    {
        setP(pid::globalPan, 75.0f);
        notes.push_back(localizedReply(lang,
            "Pan posicionado no lado direito (+75%)", "Panned to Right pocket (+75%)",
            "Paneo al lado derecho (+75%)", "Pan côté droit (+75%)", "Leicht rechts gepannt (+75%)", "Pan a destra (+75%)"));
        any = true;
    }
    else if (hitAny(norm, { "centrar", "no centro", "center pan", "centra", "al centro", "centrer", "zentrieren", "centrare" }))
    {
        setP(pid::globalPan, 0.0f);
        notes.push_back(localizedReply(lang,
            "Voz centrada (Pan C)", "Centered vocal pan",
            "Voz centrada (Pan C)", "Voix centrée (Pan C)", "Stimme zentriert (Pan C)", "Voce centrata (Pan C)"));
        any = true;
    }

    // Sibilance / Harshness fixes
    if (hitAny(norm, { "less harsh", "too harsh", "s's hurt", "sibilance", "sibilancia", "menos sibilancia", "muito estridente",
                       "menos s", "suavizar agudos", "tira esses", "ess", "demasiada s", "moins sifflant", "weniger zischen", "meno sibilante" }))
    {
        setP(pid::cleanupOn, 1.0f);
        scaledDelta(pid::deesserAmount, 22.0f);
        if (profile.hasSignal && profile.sibilancePeakHz > 4200.0f)
            setP(pid::deesserFocus, profile.sibilancePeakHz);
        scaledDelta(pid::eqAir, -12.0f);
        scaledDelta(pid::eqHighGain, -1.2f);
        notes.push_back(localizedReply(lang,
            "Reduzida a sibilância e dureza nos agudos", "Softened sibilance and harsh highs",
            "Reducida la sibilancia y dureza en agudos", "Sibilance et aigus durs adoucis",
            "Zischlaute und scharfe Höhen geglättet", "Ridotte sibilanti e asprezze sulle alte"));
        any = true;
    }

    // Brightness / Air / Presence
    if (hitAny(norm, { "mais brilho", "mais ar", "mais presenca", "brighter", "more air", "more presence", "muito escuro",
                       "too dark", "muffled", "abafado", "mas brillo", "mas aire", "plus de brillance", "plus d'air",
                       "mehr glanz", "mehr prasenz", "piu brillante", "piu aria" }))
    {
        setP(pid::toneOn, 1.0f);
        scaledDelta(pid::eqHighGain, 1.8f);
        scaledDelta(pid::eqAir, 14.0f);
        scaledDelta(pid::exciterAmount, 10.0f);
        notes.push_back(localizedReply(lang,
            "Mais brilho e ar nos agudos", "Added bright presence and air",
            "Más brillo y aire en agudos", "Plus de brillance et d'air ajoutés",
            "Mehr Brillanz und Luft hinzugefügt", "Aggiunta brillantezza e aria"));
        any = true;
    }

    // Mud / Boominess cuts
    if (hitAny(norm, { "menos graves", "tira graves", "muddy", "boomy", "lama", "muito grave", "less bass", "less mud", "less low",
                       "menos bajos", "moins de graves", "weniger bass", "meno bassi" }))
    {
        setP(pid::toneOn, 1.0f);
        scaledDelta(pid::eqLowCut, 24.0f);
        scaledDelta(pid::eqLowGain, -2.5f);
        notes.push_back(localizedReply(lang,
            "Limpos os graves e médios-graves em excesso", "Cut low-end rumble and mud",
            "Limpiados graves y medios-graves excesivos", "Graves et bas-médiums nettoyés",
            "Überschüssigen Bass und Mulm reduziert", "Puliti i bassi e medio-bassi in eccesso"));
        any = true;
    }

    // Warmth
    if (hitAny(norm, { "mais quente", "warmer", "more warmth", "mais corpo", "thin voice", "voz fina",
                       "mas calido", "plus chaud", "plus de corps", "warmer machen", "piu calda", "piu corpo" }))
    {
        setP(pid::toneOn, 1.0f);
        setP(pid::dynamicsOn, 1.0f);
        scaledDelta(pid::eqLowGain, 2.0f);
        scaledDelta(pid::tapeAmount, 14.0f);
        notes.push_back(localizedReply(lang,
            "Adicionado calor e corpo analógico", "Added low-mid body and tape warmth",
            "Añadido cuerpo y calidez analógica", "Chaleur et corps analogiques ajoutés",
            "Analoge Wärme und Fülle hinzugefügt", "Aggiunto calore e corpo analogico"));
        any = true;
    }

    // Breaths / Room noise
    if (hitAny(norm, { "breaths", "respiracao", "respiracoes", "noise", "ruido", "eco da sala", "room noise", "tira o ruido",
                       "respiracion", "souffle", "atemgerausche", "rauschen", "respiro", "rumore" }))
    {
        setP(pid::cleanupOn, 1.0f);
        scaledDelta(pid::gateThreshold, 8.0f);
        scaledDelta(pid::gateAmount, 22.0f);
        notes.push_back(localizedReply(lang,
            "Gate ajustado para cortar ruído e respirações", "Raised gate to clean breaths and room noise",
            "Puerta ajustada para limpiar ruido y respiraciones", "Gate relevé pour couper bruits et souffles",
            "Noise-Gate gegen Atemgeräusche und Rauschen erhöht", "Gate regolato per pulire respiri e rumore"));
        any = true;
    }

    // Reverb & Delay adjustments
    if (hitAny(norm, { "sem reverb", "seco", "completely dry", "no reverb", "tira o reverb", "sin reverb", "sans reverb", "ohne hall", "senza riverbero" }))
    {
        setP(pid::reverbMix, 0.0f);
        setP(pid::delayOn, 0.0f);
        notes.push_back(localizedReply(lang,
            "Voz seca (reverb e delay desligados)", "Dry vocal with reverb & delay off",
            "Voz seca (reverb y delay apagados)", "Voix sèche (reverb et delay coupés)",
            "Trockene Stimme (Hall & Delay aus)", "Voce asciutta (riverbero e delay spenti)"));
        any = true;
    }
    else if (hitAny(norm, { "menos reverb", "less reverb", "muito reverb", "too wet", "too much reverb",
                            "menos eco", "moins de reverb", "weniger hall", "meno riverbero" }))
    {
        setP(pid::spaceOn, 1.0f);
        scaledDelta(pid::reverbMix, -10.0f);
        scaledDelta(pid::spaceDuck, 15.0f);
        notes.push_back(localizedReply(lang,
            "Reverb reduzido com mais ducking para clareza", "Pulled back reverb mix for tighter focus",
            "Reverb reducida con mayor ducking para claridad", "Reverb réduite avec plus de ducking",
            "Hallanteil für mehr Klarheit reduziert", "Riverbero ridotto con più ducking per chiarezza"));
        any = true;
    }
    else if (hitAny(norm, { "mais reverb", "mais eco", "more reverb", "more space", "more echo", "more delay",
                            "mas reverb", "mas eco", "plus de reverb", "mehr hall", "piu riverbero", "piu eco" }))
    {
        setP(pid::spaceOn, 1.0f);
        scaledDelta(pid::reverbMix, 9.0f);
        setP(pid::delayOn, 1.0f);
        scaledDelta(pid::delayMix, 6.0f);
        notes.push_back(localizedReply(lang,
            "Mais reverb e ambiência espacial", "Expanded reverb and stereo delay space",
            "Más reverb y espacio estéreo", "Plus de reverb et de délai stéréo",
            "Mehr Hall und Stereo-Delay-Raum", "Più riverbero e profondità stereo"));
        any = true;
    }

    if (hitAny(norm, { "delay duck", "duck delay", "ducking no delay", "menos delay na voz", "sidechain delay" }))
    {
        setP(pid::spaceOn, 1.0f);
        setP(pid::delayOn, 1.0f);
        scaledDelta(pid::delayDuck, 22.0f);
        notes.push_back(localizedReply(lang,
            "Delay Ducking reforçado para limpar a voz principal",
            "Boosted Delay Ducking for cleaner lead intelligibility",
            "Reforzado el Delay Ducking para voz principal clara",
            "Delay Ducking renforcé pour plus de clarté vocale",
            "Delay-Ducking für klaren Lead-Gesang erhöht",
            "Delay Ducking rafforzato per maggiore chiarezza"));
        any = true;
    }
    else if (hitAny(norm, { "reverb duck", "duck reverb", "ducking no reverb", "sidechain reverb" }))
    {
        setP(pid::spaceOn, 1.0f);
        scaledDelta(pid::spaceDuck, 22.0f);
        notes.push_back(localizedReply(lang,
            "Reverb Ducking reforçado para manter a voz na frente",
            "Boosted Reverb Ducking to keep lead vocal upfront",
            "Reforzado el Reverb Ducking para voz al frente",
            "Reverb Ducking renforcé pour garder la voix devant",
            "Reverb-Ducking für direkte Präsenz erhöht",
            "Reverb Ducking rafforzato per voce in primo piano"));
        any = true;
    }

    // Specific Delay Sync divisions ("delay 1/8", "delay 1/4", "1/16", "dotted", "slapback")
    if (hitAny(norm, { "delay 1/16", "1/16 delay", "delay 1/8 dotted", "1/8 dotted", "delay pontuado", "delay 1/8", "1/8 delay",
                       "delay 1/4 dotted", "1/4 dotted", "delay 1/4", "1/4 delay", "delay 1/2", "1/2 delay", "slapback", "slap delay" }))
    {
        setP(pid::spaceOn, 1.0f);
        setP(pid::delayOn, 1.0f);
        int divIdx = 6; // 1/8
        const char* divName = "1/8";
        if      (hitAny(norm, { "1/8 dotted", "1/8d" }))              { divIdx = 7;  divName = "1/8D"; }
        else if (hitAny(norm, { "1/4 dotted", "1/4d", "pontuado" }))  { divIdx = 4;  divName = "1/4D"; }
        else if (hitAny(norm, { "1/16" }))                            { divIdx = 9;  divName = "1/16"; }
        else if (hitAny(norm, { "1/8" }))                             { divIdx = 6;  divName = "1/8"; }
        else if (hitAny(norm, { "1/4" }))                             { divIdx = 3;  divName = "1/4"; }
        else if (hitAny(norm, { "1/2" }))                             { divIdx = 1;  divName = "1/2"; }
        else if (hitAny(norm, { "slap" }))                            { divIdx = 11; divName = "Slap"; }

        setP(pid::delaySyncDiv, static_cast<float>(divIdx));
        if (currentVal(pid::delayMix) < 6.0f)
            setP(pid::delayMix, 16.0f);
        notes.push_back(localizedReply(lang,
            "Delay sincronizado ajustado para ", "Synced stereo Delay set to ",
            "Delay sincronizado ajustado a ", "Delay synchronisé réglé sur ",
            "Tempo-Delay eingestellt auf ", "Delay sincronizzato su ")
            + juce::String(divName));
        any = true;
    }

    // Natural Auto-Tune / Formant strength
    if (hitAny(norm, { "mais autotune", "mais auto-tune", "hard tune", "harder tune", "more tune", "afina mais", "mais afinado",
                       "mas autotune", "afinar mas", "plus d'autotune", "mehr autotune", "piu autotune" }))
    {
        setP(pid::tuneOn, 1.0f);
        scaledDelta(pid::tuneRetuneSpeed, 28.0f);
        scaledDelta(pid::tuneHumanize, -18.0f);
        scaledDelta(pid::tuneFlexTune, -14.0f);
        scaledDelta(pid::tuneAmount, 12.0f);
        notes.push_back(localizedReply(lang,
            "Afinação reforçada", "Increased pitch retune speed",
            "Afinación más intensa", "Correction tonale renforcée",
            "Stärkere Tonhöhenkorrektur aktiviert", "Intonazione rafforzata"));
        any = true;
    }
    else if (hitAny(norm, { "menos autotune", "menos auto-tune", "mais natural", "natural tune", "less tune", "soft tune",
                            "tira autotune", "menos robotico", "menos robótico", "mas natural", "moins robotique", "weniger autotune", "meno robotico" }))
    {
        setP(pid::tuneOn, 1.0f);
        scaledDelta(pid::tuneRetuneSpeed, -24.0f);
        scaledDelta(pid::tuneHumanize, 22.0f);
        scaledDelta(pid::tuneFlexTune, 18.0f);
        scaledDelta(pid::tuneVibrato, 18.0f);
        notes.push_back(localizedReply(lang,
            "Afinação mais humana, suave e orgânica", "Softened pitch correction with Humanize & Flex-Tune",
            "Afinación más humana, suave y orgánica", "Correction plus humaine et organique",
            "Natürlichere Tonkorrektur mit Humanize & Flex-Tune", "Correzione vocale più naturale e organica"));
        any = true;
    }

    if (hitAny(norm, { "mais humano", "humanize", "flex tune", "mais vibrato", "preserve vibrato" }))
    {
        setP(pid::tuneOn, 1.0f);
        scaledDelta(pid::tuneHumanize, 24.0f);
        scaledDelta(pid::tuneFlexTune, 20.0f);
        scaledDelta(pid::tuneVibrato, 20.0f);
        notes.push_back(localizedReply(lang,
            "Humanize, Flex-Tune e Vibrato natural reforçados", "Boosted Humanize, Flex-Tune & Natural Vibrato",
            "Humanize, Flex-Tune y Vibrato natural reforzados", "Humanize, Flex-Tune et Vibrato renforcés",
            "Humanize, Flex-Tune & Vibrato verstärkt", "Humanize, Flex-Tune e Vibrato rafforzati"));
        any = true;
    }

    if (hitAny(norm, { "voz mais grossa", "formant baixo", "deep formant", "deeper voice", "menos esquilo", "voz mas grave", "voix plus grave" }))
    {
        setP(pid::tuneOn, 1.0f);
        scaledDelta(pid::tuneFormant, -2.5f);
        notes.push_back(localizedReply(lang,
            "Formante ajustado para voz mais grave", "Lowered vocal formant for deeper chest tone",
            "Formante ajustado a voz más grave", "Formant abaissé pour voix plus grave",
            "Formant für tiefere Stimme abgesenkt", "Formante abbassata per tono più profondo"));
        any = true;
    }
    else if (hitAny(norm, { "voz mais fina", "formant alto", "higher formant", "brighter formant", "voz mas aguda" }))
    {
        setP(pid::tuneOn, 1.0f);
        scaledDelta(pid::tuneFormant, 2.0f);
        notes.push_back(localizedReply(lang,
            "Formante elevado para brilho leve", "Raised vocal formant (+2.0 st)",
            "Formante elevado", "Formant rehaussé", "Formant angehoben (+2.0 st)", "Formante alzata (+2.0 st)"));
        any = true;
    }

    // Octave Bend layers (-1 Oct / +1 Oct / Off)
    if (hitAny(norm, { "-1 octave", "-1 oct", "oitava abaixo", "octave down", "deep octave", "octava abajo", "octave inferieure" }))
    {
        setP(pid::tuneOn, 1.0f);
        setP(pid::tuneBendOctave, 0.0f); // -1 Oct
        setP(pid::tuneBendMix, 28.0f);
        setP(pid::tuneBendFormant, -3.0f);
        notes.push_back(localizedReply(lang,
            "Camada harmónica -1 Oitava ativada no Bend", "Activated -1 Octave deep harmony layer",
            "Activada capa armónica -1 Octava", "Couche harmonique -1 Octave activée",
            "Tiefe -1 Oktav-Schicht aktiviert", "Attivato strato armonico -1 Ottava"));
        any = true;
    }
    else if (hitAny(norm, { "+1 octave", "+1 oct", "oitava acima", "octave up", "high octave", "octava arriba", "octave superieure" }))
    {
        setP(pid::tuneOn, 1.0f);
        setP(pid::tuneBendOctave, 2.0f); // +1 Oct
        setP(pid::tuneBendMix, 24.0f);
        setP(pid::tuneBendFormant, 2.0f);
        notes.push_back(localizedReply(lang,
            "Camada harmónica +1 Oitava ativada no Bend", "Activated +1 Octave sparkle layer",
            "Activada capa armónica +1 Octava", "Couche harmonique +1 Octave activée",
            "Hohe +1 Oktav-Schicht aktiviert", "Attivato strato armonico +1 Ottava"));
        any = true;
    }
    else if (hitAny(norm, { "sem oitava", "no octave", "tira oitava", "octave off", "sin octava" }))
    {
        setP(pid::tuneBendOctave, 1.0f); // Off
        setP(pid::tuneBendMix, 0.0f);
        notes.push_back(localizedReply(lang,
            "Camada de Octave Bend desligada", "Turned Octave Bend layer off",
            "Capa de octava apagada", "Couche d'octave coupée",
            "Oktav-Schicht deaktiviert", "Strato ottava disattivato"));
        any = true;
    }

    // Compression / Punch / Aggressiveness
    if (hitAny(norm, { "mais compressao", "mais punch", "mais agressivo", "more punch", "in your face", "consistent", "nivelado",
                       "mas compresion", "plus de punch", "mehr druck", "piu compressione" }))
    {
        setP(pid::dynamicsOn, 1.0f);
        scaledDelta(pid::compAmount, 16.0f);
        scaledDelta(pid::glueAmount, 12.0f);
        notes.push_back(localizedReply(lang,
            "Compressão e presença reforçadas", "Boosted compression & forward punch",
            "Compresión y pegada reforzadas", "Compression et punch renforcés",
            "Kompression und Durchsetzungskraft erhöht", "Compressione e punch rafforzati"));
        any = true;
    }

    // FX Rack toggles (Phone, Lo-Fi, Distortion, Widener, Chorus, Phaser, Wobble, Ensemble, Tube Drive)
    auto setFxSlot = [&](int typeIdx, float amount, const char* ptMsg, const char* enMsg)
    {
        const bool fxAlreadyActive = (currentVal(pid::fxOn) >= 0.5f) && (currentVal(pid::fx1Type) >= 0.5f);
        setP(pid::fxOn, 1.0f);
        if (! fxAlreadyActive || static_cast<int>(std::round(currentVal(pid::fx1Type))) == typeIdx)
        {
            setP(pid::fx1Type, static_cast<float>(typeIdx));
            setP(pid::fx1Amount, amount);
        }
        else
        {
            setP(pid::fx2Type, static_cast<float>(typeIdx));
            setP(pid::fx2Amount, amount);
        }
        notes.push_back(localizedReply(lang, ptMsg, enMsg));
        any = true;
    };

    if (hitAny(norm, { "phone", "telefone", "telefono", "radio", "megaphone", "megafone" }))
        setFxSlot(10, 82.0f, "Efeito de telefone ativado no FX", "Activated crisp Phone band-pass FX");
    if (hitAny(norm, { "lofi", "lo-fi", "vinyl", "cassette" }))
        setFxSlot(9, 60.0f, "Textura Lo-Fi Tape ativada no FX", "Activated Lo-Fi Tape FX");
    if (hitAny(norm, { "distortion", "distorcao", "distorsion", "overdrive", "saturado", "rasgado" }))
        setFxSlot(6, 42.0f, "Distorção analógica nivelada no FX", "Activated level-matched Distortion FX");
    if (hitAny(norm, { "widener", "wider", "mais largo", "estereo", "estéreo", "mas ancho", "plus large", "breiter", "piu largo" }))
        setFxSlot(1, 36.0f, "Largura estéreo alargada (mono-safe)", "Expanded mono-safe stereo width");
    if (hitAny(norm, { "chorus", "coro" }))
        setFxSlot(2, 42.0f, "Chorus estéreo rico ativado no FX", "Activated lush stereo Chorus FX");
    if (hitAny(norm, { "phaser", "phase" }))
        setFxSlot(4, 38.0f, "Phaser analógico ativado no FX", "Activated swirling analog Phaser FX");
    if (hitAny(norm, { "wobble", "vibrato fx", "tremolo" }))
        setFxSlot(3, 44.0f, "Textura Wobble analógica ativada no FX", "Activated analog Wobble FX");
    if (hitAny(norm, { "ensemble", "unison", "super unison" }))
        setFxSlot(5, 48.0f, "Ensemble multi-vozes ativado no FX", "Activated multi-voice Ensemble FX");
    if (hitAny(norm, { "tube drive", "valvula", "valvular" }))
        setFxSlot(8, 44.0f, "Saturação Tube Drive ativada no FX", "Activated warm Tube Drive FX");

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
    res.providerLabel = "Offline Smart Engine v5";

    const juce::String norm = normalizeAscii(request);
    const PromptLang lang = detectPromptLanguage(norm);
    const bool isPt = (lang == PromptLang::Pt);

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

    const auto& db = getArtistDatabase();

    // Collect distinct exact artist matches ordered by position and alias length
    struct ArtistHit
    {
        const ArtistSignature* sig = nullptr;
        int start = 0;
        int end = 0;
        int len = 0;
    };
    std::vector<ArtistHit> exactHits;

    for (const auto& sig : db)
    {
        ArtistHit bestForSig;
        for (const char* alias : sig.aliases)
        {
            int s = 0, e = 0;
            if (findTokenSpan(norm, alias, s, e))
            {
                const int len = static_cast<int>(normalizeAscii(alias).trim().length());
                if (len > bestForSig.len)
                    bestForSig = { &sig, s, e, len };
            }
        }
        if (bestForSig.sig != nullptr)
            exactHits.push_back(bestForSig);
    }

    // Deduplicate overlapping hits keeping longest match first
    std::sort(exactHits.begin(), exactHits.end(), [](const ArtistHit& a, const ArtistHit& b)
    {
        if (a.len != b.len) return a.len > b.len;
        return a.start < b.start;
    });

    std::vector<ArtistHit> chosenHits;
    for (const auto& h : exactHits)
    {
        bool overlaps = false;
        for (const auto& c : chosenHits)
        {
            if (c.sig == h.sig || (h.start < c.end && h.end > c.start))
            {
                overlaps = true;
                break;
            }
        }
        if (! overlaps)
            chosenHits.push_back(h);
    }

    // Re-order chosenHits by prompt order when doing hybrid blends
    std::sort(chosenHits.begin(), chosenHits.end(), [](const ArtistHit& a, const ArtistHit& b)
    {
        return a.start < b.start;
    });

    const bool hasBlendCue = hitAny(norm, { "mistura", "fusao", "junta", "blend", "hybrid", "hibrido",
                                            "mix of", "style of", "com ", " with ", " feat", " ft ", " vs ", " + ", " x ", " e ", " y ", " et ", " und " });

    bool matchedFull = false;
    if (chosenHits.size() >= 2 && (hasBlendCue || chosenHits.size() == 2))
    {
        // Hybrid 2-Artist Blending!
        const ArtistSignature* sigA = chosenHits[0].sig;
        const ArtistSignature* sigB = chosenHits[1].sig;
        matchedFull = true;
        matchedDisplayName = voxcraft::u8(sigA->displayName) + " x " + voxcraft::u8(sigB->displayName);

        resetToCleanTemplate(setParam);
        std::map<juce::String, float> mapA = res.parameterChanges;
        std::map<juce::String, float> mapB = res.parameterChanges;
        for (const auto& ov : sigA->overrides)
            if (const auto* s = voxcraft::params::findSpec(ov.first))
                mapA[ov.first] = voxcraft::params::clampSpecValue(*s, ov.second);
        for (const auto& ov : sigB->overrides)
            if (const auto* s = voxcraft::params::findSpec(ov.first))
                mapB[ov.first] = voxcraft::params::clampSpecValue(*s, ov.second);

        for (const auto& spec : voxcraft::params::getAllSpecs())
        {
            const juce::String id(spec.id);
            if (id == pid::tuneMode || id == pid::autoGain || id == pid::masterBypass || id == pid::recMuteMode)
                continue;

            const float va = mapA.count(id) ? mapA[id] : spec.defaultVal;
            const float vb = mapB.count(id) ? mapB[id] : spec.defaultVal;
            if (spec.kind == voxcraft::params::ParamKind::Float)
                setParam(spec.id, 0.5f * va + 0.5f * vb);
            else if (spec.kind == voxcraft::params::ParamKind::Bool)
                setParam(spec.id, (va >= 0.5f || vb >= 0.5f) ? 1.0f : 0.0f);
            else
                setParam(spec.id, (std::abs(mapA[id] - spec.defaultVal) > 1e-4f) ? va : vb);
        }

        // Preserve both artists' signature FX if distinct
        const float fxA = mapA.count(pid::fx1Type) ? mapA[pid::fx1Type] : 0.0f;
        const float fxB = mapB.count(pid::fx1Type) ? mapB[pid::fx1Type] : 0.0f;
        if (fxA >= 0.5f && fxB >= 0.5f && std::abs(fxA - fxB) > 0.5f)
        {
            setParam(pid::fxOn, 1.0f);
            setParam(pid::fx1Type, fxA);
            setParam(pid::fx1Amount, mapA[pid::fx1Amount] * 0.85f);
            setParam(pid::fx2Type, fxB);
            setParam(pid::fx2Amount, mapB[pid::fx1Amount] * 0.75f);
        }

        notes.push_back(localizedReply(lang,
            "Fusão híbrida criada entre ",
            "Hybrid blend crafted from ",
            "Fusión híbrida creada entre ",
            "Fusion hybride créée entre ",
            "Hybride Mischung erstellt aus ",
            "Fusione ibrida creata tra ")
            + matchedDisplayName + ".");
    }
    else if (! exactHits.empty())
    {
        // Re-pick longest match overall (exactHits is sorted by len descending before deduplication? wait: let's find max len)
        const ArtistHit* best = &exactHits[0];
        for (const auto& h : exactHits)
            if (h.len > best->len) best = &h;

        const ArtistSignature* bestSig = best->sig;
        matchedFull = true;
        matchedDisplayName = voxcraft::u8(bestSig->displayName);
        resetToCleanTemplate(setParam);
        for (const auto& ov : bestSig->overrides)
            setParam(ov.first, ov.second);
        notes.push_back(voxcraft::u8(isPt ? bestSig->replyPt : bestSig->replyEn));
    }
    else
    {
        // Damerau-Levenshtein Fuzzy Alias Fallback for typos ("briant barnes", "travis scot", etc.)
        const auto words = tokenizeWords(norm);
        const ArtistSignature* fuzzySig = nullptr;
        int bestScore = -9999;

        for (const auto& sig : db)
        {
            for (const char* alias : sig.aliases)
            {
                int s = 0, e = 0, aLen = 0;
                if (fuzzyMatchAlias(words, alias, s, e, aLen))
                {
                    const int score = aLen * 10;
                    if (score > bestScore)
                    {
                        bestScore = score;
                        fuzzySig = &sig;
                    }
                }
            }
        }

        if (fuzzySig != nullptr)
        {
            matchedFull = true;
            matchedDisplayName = voxcraft::u8(fuzzySig->displayName);
            resetToCleanTemplate(setParam);
            for (const auto& ov : fuzzySig->overrides)
                setParam(ov.first, ov.second);
            notes.push_back(localizedReply(lang,
                "Perfil reconhecido (~): ", "Matched profile (~): ",
                "Perfil reconocido (~): ", "Profil reconnu (~) : ",
                "Profil erkannt (~): ", "Profilo riconosciuto (~): ")
                + voxcraft::u8(isPt ? fuzzySig->replyPt : fuzzySig->replyEn));
        }
    }

    // Genre / Template Fallbacks when no artist matched
    if (! matchedFull)
    {
        if (hitAny(norm, { "drill", "uk drill", "ny drill" }))
        {
            matchedFull = true;
            matchedDisplayName = "UK / NY Drill";
            resetToCleanTemplate(setParam);
            setParam(pid::tuneScale, 2.0f); setParam(pid::tuneRetuneSpeed, 62.0f);
            setParam(pid::tuneHumanize, 24.0f); setParam(pid::tuneFlexTune, 18.0f);
            setParam(pid::eqCharacter, 1.0f); setParam(pid::eqLowCut, 108.0f); setParam(pid::eqLowGain, -1.6f);
            setParam(pid::eqMidFreq, 2800.0f); setParam(pid::eqMidGain, 2.4f); setParam(pid::eqHighGain, 2.0f); setParam(pid::eqAir, 24.0f);
            setParam(pid::compCharacter, 5.0f); setParam(pid::compAmount, 70.0f); setParam(pid::glueAmount, 40.0f);
            setParam(pid::reverbType, 2.0f); setParam(pid::reverbMix, 15.0f); setParam(pid::reverbTime, 1.4f); setParam(pid::reverbTone, -25.0f);
            setParam(pid::delayOn, 1.0f); setParam(pid::delaySyncDiv, 7.0f); setParam(pid::delayMix, 14.0f);
            notes.push_back(localizedReply(lang,
                "Cadeia Drill agressiva com FET punch, graves limpos e delay 1/8D.",
                "Aggressive Drill vocal chain with FET punch, tight lows & 1/8D throws."));
        }
        else if (hitAny(norm, { "afrobeats", "afropop", "afro ", "amapiano" }))
        {
            matchedFull = true;
            matchedDisplayName = "Afrobeats Bounce";
            resetToCleanTemplate(setParam);
            setParam(pid::tuneScale, 2.0f); setParam(pid::tuneRetuneSpeed, 56.0f);
            setParam(pid::tuneHumanize, 36.0f); setParam(pid::tuneFlexTune, 28.0f);
            setParam(pid::eqCharacter, 3.0f); setParam(pid::eqLowCut, 88.0f); setParam(pid::eqHighGain, 2.2f); setParam(pid::eqAir, 28.0f);
            setParam(pid::compCharacter, 2.0f); setParam(pid::compAmount, 52.0f); setParam(pid::glueAmount, 30.0f); setParam(pid::tapeAmount, 22.0f);
            setParam(pid::reverbType, 1.0f); setParam(pid::reverbMix, 20.0f); setParam(pid::reverbTime, 1.7f);
            setParam(pid::delayOn, 1.0f); setParam(pid::delaySyncDiv, 7.0f); setParam(pid::delayMix, 18.0f); setParam(pid::delayFeedback, 32.0f);
            notes.push_back(localizedReply(lang,
                "Cadeia Afrobeats calorosa e rítmica com Smooth comp e 1/8D groove delay.",
                "Warm rhythmic Afrobeats vocal with Smooth leveling & 1/8D groove delay."));
        }
        else if (hitAny(norm, { "reggaeton", "perreo", "latin urban", "urbano" }))
        {
            matchedFull = true;
            matchedDisplayName = "Latin Reggaeton";
            resetToCleanTemplate(setParam);
            setParam(pid::tuneScale, 2.0f); setParam(pid::tuneRetuneSpeed, 66.0f);
            setParam(pid::tuneHumanize, 26.0f); setParam(pid::tuneFlexTune, 22.0f);
            setParam(pid::eqCharacter, 1.0f); setParam(pid::eqLowCut, 96.0f); setParam(pid::eqHighGain, 2.4f); setParam(pid::eqAir, 32.0f);
            setParam(pid::compCharacter, 0.0f); setParam(pid::compAmount, 60.0f); setParam(pid::glueAmount, 36.0f);
            setParam(pid::reverbType, 5.0f); setParam(pid::reverbMix, 19.0f); setParam(pid::reverbTime, 1.8f);
            setParam(pid::delayOn, 1.0f); setParam(pid::delaySyncDiv, 6.0f); setParam(pid::delayMix, 15.0f);
            notes.push_back(localizedReply(lang,
                "Cadeia Reggaeton moderna com brilho frontal, Plate e 1/8 delay.",
                "Modern Reggaeton chain with forward punch, Plate reverb & 1/8 throws."));
        }
        else if (hitAny(norm, { "podcast", "locucao", "voiceover", "broadcast", "youtube", "asmr" }))
        {
            matchedFull = true;
            matchedDisplayName = "Podcast Broadcast";
            resetToCleanTemplate(setParam);
            setParam(pid::tuneOn, 0.0f);
            setParam(pid::gateThreshold, -50.0f); setParam(pid::gateAmount, 52.0f); setParam(pid::deesserAmount, 38.0f);
            setParam(pid::eqCharacter, 3.0f); setParam(pid::eqLowCut, 74.0f); setParam(pid::eqLowGain, 2.0f);
            setParam(pid::eqHighGain, 1.4f); setParam(pid::eqAir, 12.0f);
            setParam(pid::compCharacter, 2.0f); setParam(pid::compAmount, 56.0f); setParam(pid::glueAmount, 34.0f);
            setParam(pid::spaceOn, 0.0f); setParam(pid::reverbMix, 0.0f);
            notes.push_back(localizedReply(lang,
                "Cadeia Broadcast seca e articulada para voz falada, sem reverb.",
                "Dry broadcast vocal chain for speech/podcast clarity with zero reverb."));
        }
        else if (hitAny(norm, { "r&b", "rnb", "soul", "warm", "quente", "sedoso", "silky" }) && ! hitAny(norm, { "mais quente", "more warmth" }))
        {
            matchedFull = true;
            matchedDisplayName = "Warm R&B";
            resetToCleanTemplate(setParam);
            setParam(pid::tuneScale, 2.0f); setParam(pid::tuneRetuneSpeed, 42.0f);
            setParam(pid::tuneHumanize, 48.0f); setParam(pid::tuneFlexTune, 34.0f); setParam(pid::tuneVibrato, 66.0f); setParam(pid::tuneAmount, 100.0f);
            setParam(pid::eqCharacter, 3.0f); setParam(pid::eqLowCut, 84.0f); setParam(pid::eqLowGain, 1.2f);
            setParam(pid::eqHighGain, 1.6f); setParam(pid::eqAir, 24.0f);
            setParam(pid::compCharacter, 1.0f); setParam(pid::compAmount, 50.0f); setParam(pid::glueAmount, 34.0f); setParam(pid::tapeAmount, 28.0f);
            setParam(pid::reverbType, 8.0f); setParam(pid::reverbMix, 21.0f); setParam(pid::reverbTime, 2.1f); setParam(pid::reverbTone, -18.0f);
            setParam(pid::delayOn, 1.0f); setParam(pid::delaySyncDiv, 3.0f); setParam(pid::delayMix, 12.0f);
            notes.push_back(localizedReply(lang,
                "Cadeia R&B quente e sedosa com Chamber e calor de fita.",
                "Silky warm R&B chain with Chamber & Tape sheen.",
                "Cadena R&B cálida y sedosa con Chamber y calidez de cinta.",
                "Chaîne R&B chaude et soyeuse avec Chamber et chaleur bande.",
                "Seidig warme R&B-Kette mit Chamber-Hall und Tape-Sättigung.",
                "Catena R&B calda e setosa con Chamber e calore analogico."));
        }
        else if (hitAny(norm, { "trap", "hip-hop", "hip hop", "rap", "melodic trap" }))
        {
            matchedFull = true;
            matchedDisplayName = "Melodic Trap";
            resetToCleanTemplate(setParam);
            setParam(pid::tuneScale, 2.0f); setParam(pid::tuneRetuneSpeed, 80.0f);
            setParam(pid::tuneHumanize, 16.0f); setParam(pid::tuneFlexTune, 12.0f); setParam(pid::tuneVibrato, 28.0f); setParam(pid::tuneAmount, 100.0f);
            setParam(pid::eqCharacter, 1.0f); setParam(pid::eqLowCut, 100.0f); setParam(pid::eqLowGain, -1.2f);
            setParam(pid::eqMidFreq, 2500.0f); setParam(pid::eqMidGain, 1.8f); setParam(pid::eqHighGain, 2.2f); setParam(pid::eqAir, 26.0f);
            setParam(pid::compCharacter, 0.0f); setParam(pid::compAmount, 62.0f); setParam(pid::glueAmount, 36.0f);
            setParam(pid::reverbType, 2.0f); setParam(pid::reverbMix, 20.0f); setParam(pid::reverbTime, 2.2f); setParam(pid::reverbTone, -18.0f);
            setParam(pid::delayOn, 1.0f); setParam(pid::delaySyncDiv, 3.0f); setParam(pid::delayMix, 13.0f);
            notes.push_back(localizedReply(lang,
                "Cadeia Melodic Trap moderna com punch e Dark Hall controlado.",
                "Modern Melodic Trap chain with crisp punch & Dark Hall.",
                "Cadena Melodic Trap moderna con pegada y Dark Hall.",
                "Chaîne Trap mélodique moderne avec punch et Dark Hall.",
                "Moderne Melodic-Trap-Kette mit Punch und Dark Hall.",
                "Catena Melodic Trap moderna con punch e Dark Hall."));
        }
        else if (hitAny(norm, { "pop", "radio", "mainstream", "moderno", "limpo", "clean" }) && ! hitAny(norm, { "limpa", "clean breaths" }))
        {
            matchedFull = true;
            matchedDisplayName = "Modern Radio Pop";
            resetToCleanTemplate(setParam);
            setParam(pid::tuneRetuneSpeed, 34.0f);
            setParam(pid::tuneHumanize, 52.0f); setParam(pid::tuneFlexTune, 36.0f); setParam(pid::tuneVibrato, 70.0f); setParam(pid::tuneAmount, 100.0f);
            setParam(pid::eqCharacter, 6.0f); setParam(pid::eqLowCut, 96.0f); setParam(pid::eqHighGain, 2.2f); setParam(pid::eqAir, 32.0f);
            setParam(pid::compCharacter, 0.0f); setParam(pid::compAmount, 54.0f); setParam(pid::glueAmount, 34.0f);
            setParam(pid::reverbType, 1.0f); setParam(pid::reverbMix, 17.0f); setParam(pid::reverbTime, 1.6f);
            setParam(pid::fxOn, 1.0f); setParam(pid::fx1Type, 1.0f); setParam(pid::fx1Amount, 18.0f);
            notes.push_back(localizedReply(lang,
                "Cadeia Pop moderna de estúdio: brilho polido, Short Plate e largura sutil.",
                "Modern radio-ready Pop chain with Short Plate & air.",
                "Cadena Pop de radio moderna con Short Plate y aire.",
                "Chaîne Pop moderne studio avec Short Plate et brillance.",
                "Radiotaugliche Pop-Kette mit Short Plate & feiner Breite.",
                "Catena Pop moderna da studio con Short Plate e aria."));
        }
    }

    if (matchedFull)
        compensateForVoice(profile, res.parameterChanges, apvts, notes, lang);

    applyKeyAndScale(norm, profile, matchedFull, setParam, notes, lang);
    applyIncrementalTweaks(norm, currentVal, setParam, deltaParam, profile, notes, lang, matchedFull);

    // Ensure Master Bypass is off whenever user asks for a mix (unless they explicitly asked to bypass)
    if (! res.parameterChanges.empty() && ! hitAny(norm, { "bypass", "desligar plugin" }))
        setParam(pid::masterBypass, 0.0f);

    if (res.parameterChanges.empty())
    {
        matchedFull = true;
        matchedDisplayName = localizedReply(lang,
            "Mix Pro Adaptado", "Tailored Pro Mix",
            "Mix Pro Adaptado", "Mix Pro Adapté", "Angepasster Pro-Mix", "Mix Pro Adattato");
        resetToCleanTemplate(setParam);
        compensateForVoice(profile, res.parameterChanges, apvts, notes, lang);
        applyKeyAndScale(norm, profile, true, setParam, notes, lang);
        notes.push_back(localizedReply(lang,
            "Cadeia vocal profissional calibrada para a tua voz.",
            "Balanced pro vocal chain tailored to your voice.",
            "Cadena vocal profesional calibrada para tu voz.",
            "Chaîne vocale professionnelle calibrée pour votre voix.",
            "Professionelle Gesangskette auf deine Stimme abgestimmt.",
            "Catena vocale professionale calibrata sulla tua voce."));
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
        reply << localizedReply(lang,
            "\n(Dica: clica em 'Analisar Voz' e carrega Play para calibrar exatamente ao teu microfone!)",
            "\n(Tip: click 'Analyze Voice' and press Play to calibrate precisely to your voice!)",
            "\n(Consejo: haz clic en 'Analizar Voz' y pulsa Play para calibrar a tu micrófono!)",
            "\n(Astuce : cliquez sur 'Analyser Voix' puis Play pour calibrer exactement votre micro !)",
            "\n(Tipp: Klicke auf 'Stimme analysieren' und Play für exakte Mikrofon-Kalibrierung!)",
            "\n(Suggerimento: clicca 'Analizza Voce' e Play per calibrare esattamente sul tuo microfono!)");
    }

    res.replyText = reply;
    return res;
}

} // namespace voxcraft::ai

