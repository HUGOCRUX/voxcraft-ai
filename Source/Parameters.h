#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace voxcraft
{
inline juce::String u8(const char* utf8Str)
{
    return (utf8Str != nullptr) ? juce::String::fromUTF8(utf8Str) : juce::String();
}
} // namespace voxcraft

namespace voxcraft::params
{

enum class ParamKind
{
    Bool,
    Choice,
    Float
};

struct ParamSpec
{
    const char* id;
    const char* name;
    const char* module;
    ParamKind kind;
    float minVal;
    float maxVal;
    float defaultVal;
    float skewFactor;
    const char* unit;
    std::vector<const char*> choices;
    const char* aiHint;
};

namespace ids
{
    inline constexpr const char* masterBypass    = "master_bypass";
    inline constexpr const char* autoGain        = "auto_gain";
    inline constexpr const char* globalPan       = "global_pan";
    inline constexpr const char* inputGain       = "input_gain";
    inline constexpr const char* outputGain      = "output_gain";
    inline constexpr const char* globalMix       = "global_mix";
    inline constexpr const char* recMuteMode     = "rec_mute_mode";

    inline constexpr const char* tuneOn          = "tune_on";
    inline constexpr const char* tuneMode        = "tune_mode";
    inline constexpr const char* tuneKey         = "tune_key";
    inline constexpr const char* tuneScale       = "tune_scale";
    inline constexpr const char* tuneRetuneSpeed = "tune_retune_speed";
    inline constexpr const char* tuneHumanize    = "tune_humanize";
    inline constexpr const char* tuneFlexTune    = "tune_flex_tune";
    inline constexpr const char* tuneVibrato     = "tune_vibrato";
    inline constexpr const char* tuneAmount      = "tune_amount";
    inline constexpr const char* tuneFormant     = "tune_formant";
    inline constexpr const char* tuneDetune      = "tune_detune";
    inline constexpr const char* tuneVoiceType   = "tune_voice_type";
    inline constexpr const char* tuneNoteMask    = "tune_note_mask";
    inline constexpr const char* tuneBendOctave  = "tune_bend_octave";
    inline constexpr const char* tuneBendFormant = "tune_bend_formant";
    inline constexpr const char* tuneBendMix     = "tune_bend_mix";

    inline constexpr const char* cleanupOn       = "cleanup_on";
    inline constexpr const char* deesserAmount   = "deesser_amount";
    inline constexpr const char* deesserFocus    = "deesser_focus";
    inline constexpr const char* gateThreshold   = "gate_threshold";
    inline constexpr const char* gateAmount      = "gate_amount";
    inline constexpr const char* gateRelease     = "gate_release";

    inline constexpr const char* toneOn          = "tone_on";
    inline constexpr const char* eqCharacter     = "eq_character";
    inline constexpr const char* eqLowCut        = "eq_low_cut";
    inline constexpr const char* eqHighCut       = "eq_high_cut";
    inline constexpr const char* eqLowGain       = "eq_low_gain";
    inline constexpr const char* eqMidFreq       = "eq_mid_freq";
    inline constexpr const char* eqMidGain       = "eq_mid_gain";
    inline constexpr const char* eqMidQ          = "eq_mid_q";
    inline constexpr const char* eqHighGain      = "eq_high_gain";
    inline constexpr const char* eqAir           = "eq_air";

    inline constexpr const char* dynamicsOn      = "dynamics_on";
    inline constexpr const char* compCharacter   = "comp_character";
    inline constexpr const char* compAmount      = "comp_amount";
    inline constexpr const char* glueAmount      = "glue_amount";
    inline constexpr const char* tapeAmount      = "tape_amount";
    inline constexpr const char* exciterAmount   = "exciter_amount";

    inline constexpr const char* spaceOn         = "space_on";
    inline constexpr const char* reverbType      = "reverb_type";
    inline constexpr const char* reverbMix       = "reverb_mix";
    inline constexpr const char* reverbTime      = "reverb_time";
    inline constexpr const char* reverbTone      = "reverb_tone";
    inline constexpr const char* delayOn         = "delay_on";
    inline constexpr const char* delaySyncDiv    = "delay_sync_div";
    inline constexpr const char* delayMix        = "delay_mix";
    inline constexpr const char* delayFeedback   = "delay_feedback";
    inline constexpr const char* delayTone       = "delay_tone";
    inline constexpr const char* spaceDuck       = "space_duck";
    inline constexpr const char* delayDuck       = "delay_duck";

    inline constexpr const char* fxOn            = "fx_on";
    inline constexpr const char* fx1Type         = "fx1_type";
    inline constexpr const char* fx1Amount       = "fx1_amount";
    inline constexpr const char* fx1PostSpace    = "fx1_post_space";
    inline constexpr const char* fx2Type         = "fx2_type";
    inline constexpr const char* fx2Amount       = "fx2_amount";
    inline constexpr const char* fx2PostSpace    = "fx2_post_space";
}

inline const std::vector<const char*>& tuneModeChoices()
{
    static const std::vector<const char*> c { "Live", "Studio" };
    return c;
}

inline const std::vector<const char*>& recMuteChoices()
{
    static const std::vector<const char*> c { "Off", "Auto Rec", "Mute Live" };
    return c;
}

inline const std::vector<const char*>& keyChoices()
{
    static const std::vector<const char*> c { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return c;
}

inline const std::vector<const char*>& scaleChoices()
{
    static const std::vector<const char*> c {
        "Chromatic", "Major", "Minor", "Harmonic Min", "Melodic Min",
        "Pentatonic Maj", "Pentatonic Min", "Blues", "Dorian", "Mixolydian", "Custom"
    };
    return c;
}

inline const std::vector<const char*>& voiceTypeChoices()
{
    static const std::vector<const char*> c { "Auto", "Soprano", "Alto / Tenor", "Low Male" };
    return c;
}

inline const std::vector<const char*>& bendOctaveChoices()
{
    static const std::vector<const char*> c { "-1 Oct", "Off", "+1 Oct" };
    return c;
}

inline const std::vector<const char*>& eqCharacterChoices()
{
    static const std::vector<const char*> c {
        "Natural", "Modern", "Clarity", "Classic", "Clean", "Tube", "Uptown", "Contour"
    };
    return c;
}

inline const std::vector<const char*>& compCharacterChoices()
{
    static const std::vector<const char*> c {
        "Punch", "Silk", "Smooth", "Warm", "Dense", "FET"
    };
    return c;
}

inline const std::vector<const char*>& reverbTypeChoices()
{
    static const std::vector<const char*> c {
        "Large Room", "Short Plate", "Dark Hall", "Digital", "Room",
        "Plate", "Sparkle", "Bright Hall", "Chamber", "Clear Hall",
        "Infinite", "Vintage", "Ambiance", "Arena"
    };
    return c;
}

inline const std::vector<const char*>& delaySyncChoices()
{
    static const std::vector<const char*> c {
        "1/1", "1/2", "1/2D", "1/4", "1/4D", "1/4T",
        "1/8", "1/8D", "1/8T", "1/16", "1/16T", "Slap"
    };
    return c;
}

inline const std::vector<const char*>& fxTypeChoices()
{
    static const std::vector<const char*> c {
        "None", "Widener", "Chorus", "Wobble", "Phaser", "Ensemble",
        "Distortion", "Analog Warmth", "Tube Drive", "Lo-Fi Tape", "Phone"
    };
    return c;
}

inline const std::vector<ParamSpec>& getAllSpecs()
{
    static const std::vector<ParamSpec> specs = {
        // Global (7)
        { ids::masterBypass, "Master Bypass", "Global", ParamKind::Bool,  0.0f,   1.0f,  0.0f,   1.0f, "",  {}, "Bypass entire vocal chain to latency-aligned dry vocal" },
        { ids::autoGain,     "Auto Gain",     "Global", ParamKind::Bool,  0.0f,   1.0f,  0.0f,   1.0f, "",  {}, "Enable calibrated post-recording Auto-Gain input/output leveling" },
        { ids::globalPan,    "Pan",           "Global", ParamKind::Float,-100.0f, 100.0f, 0.0f,   1.0f, "%", {}, "Stereo pan: -100%=Left Ear Only, 0%=Center, +100%=Right Ear Only" },
        { ids::inputGain,    "Input Gain",    "Global", ParamKind::Float,-24.0f,  24.0f, 0.0f,   1.0f, "dB",{}, "Input trim in dB" },
        { ids::outputGain,   "Output Gain",   "Global", ParamKind::Float,-24.0f,  24.0f, 0.0f,   1.0f, "dB",{}, "Output trim in dB" },
        { ids::globalMix,    "Mix",           "Global", ParamKind::Float,  0.0f, 100.0f, 100.0f, 1.0f, "%", {}, "Global dry/wet parallel mix %" },
        { ids::recMuteMode,  "Rec Mute",      "Global", ParamKind::Choice, 0.0f,   2.0f,   0.0f, 1.0f, "",  recMuteChoices(), "Mute live vocal monitoring while recording; auto-unmutes during playback" },

        // Tune (16)
        { ids::tuneOn,          "Tune Active",     "Tune", ParamKind::Bool,   0.0f, 1.0f,    1.0f,  1.0f, "",   {}, "Enable pitch correction" },
        { ids::tuneMode,        "Tune Mode",       "Tune", ParamKind::Choice, 0.0f, 1.0f,    1.0f,  1.0f, "",   tuneModeChoices(), "Live (ultra-low latency) or Studio (HQ post-recording & live)" },
        { ids::tuneKey,         "Key",             "Tune", ParamKind::Choice, 0.0f, 11.0f,   0.0f,  1.0f, "",   keyChoices(), "Musical root note C..B" },
        { ids::tuneScale,       "Scale",           "Tune", ParamKind::Choice, 0.0f, 10.0f,   0.0f,  1.0f, "",   scaleChoices(), "Musical scale (11 options including Custom piano mask)" },
        { ids::tuneRetuneSpeed, "Retune Speed",    "Tune", ParamKind::Float,  0.0f, 100.0f,  28.0f, 1.0f, "%",  {}, "0%=transparent natural, 100%=tight modern pitch lock" },
        { ids::tuneHumanize,    "Humanize",        "Tune", ParamKind::Float,  0.0f, 100.0f,  48.0f, 1.0f, "%",  {}, "Natural transition softening on sustained notes %" },
        { ids::tuneFlexTune,    "Flex-Tune",       "Tune", ParamKind::Float,  0.0f, 100.0f,  35.0f, 1.0f, "%",  {}, "Allow expressive vocal scoops and subtle vibrato near target note %" },
        { ids::tuneVibrato,     "Natural Vibrato", "Tune", ParamKind::Float,  0.0f, 100.0f,  65.0f, 1.0f, "%",  {}, "Preserve natural singer vibrato modulation %" },
        { ids::tuneAmount,      "Tune Intensity",  "Tune", ParamKind::Float,  0.0f, 100.0f, 100.0f, 1.0f, "%",  {}, "Pitch correction pull strength % (100% series, zero dry/wet phasing)" },
        { ids::tuneFormant,     "Voice Formant",   "Tune", ParamKind::Float,-12.0f, 12.0f,   0.0f,  1.0f, "st", {}, "Formant character shift (-12..+12 semitones)" },
        { ids::tuneDetune,      "Detune",          "Tune", ParamKind::Float,-50.0f, 50.0f,   0.0f,  1.0f, "ct", {}, "Fine reference pitch offset in cents (-50..+50)" },
        { ids::tuneVoiceType,   "Voice Type",      "Tune", ParamKind::Choice, 0.0f, 3.0f,    0.0f,  1.0f, "",   voiceTypeChoices(), "Detector register: Auto, Soprano, Alto/Tenor, or Low Male" },
        { ids::tuneNoteMask,    "Scale Note Mask", "Tune", ParamKind::Float,  0.0f, 4095.0f, 4095.0f,1.0f,"",   {}, "12-bit C..B active note mask for Custom scale (4095 = all)" },
        { ids::tuneBendOctave,  "Octave Bend",     "Tune", ParamKind::Choice, 0.0f, 2.0f,    1.0f,  1.0f, "",   bendOctaveChoices(), "-1 Oct, Off, or +1 Oct layer" },
        { ids::tuneBendFormant, "Bend Formant",    "Tune", ParamKind::Float,-12.0f, 12.0f,   0.0f,  1.0f, "st", {}, "Formant shift on octave bend (-12..+12 semitones)" },
        { ids::tuneBendMix,     "Bend Mix",        "Tune", ParamKind::Float,  0.0f, 100.0f,  0.0f,  1.0f, "%",  {}, "Blend of octave bend layer %" },

        // Cleanup (6)
        { ids::cleanupOn,     "Cleanup Active", "Cleanup", ParamKind::Bool,  0.0f,     1.0f,     1.0f,   1.0f, "",   {}, "Enable de-esser & gate" },
        { ids::deesserAmount, "De-Esser",       "Cleanup", ParamKind::Float, 0.0f,     100.0f,   25.0f,  1.0f, "%",  {}, "Sibilance reduction amount %" },
        { ids::deesserFocus,  "De-Ess Focus",   "Cleanup", ParamKind::Float, 4000.0f,  10500.0f, 6800.0f,0.6f, "Hz", {}, "Center frequency for harsh S/T (4000..10500 Hz)" },
        { ids::gateThreshold, "Gate Threshold", "Cleanup", ParamKind::Float, -80.0f,   -12.0f,   -58.0f, 1.0f, "dB", {}, "Gate open threshold (-80..-12 dB)" },
        { ids::gateAmount,    "Gate Amount",    "Cleanup", ParamKind::Float, 0.0f,     100.0f,   35.0f,  1.0f, "%",  {}, "Noise/breath attenuation depth %" },
        { ids::gateRelease,   "Gate Release",   "Cleanup", ParamKind::Float, 25.0f,    500.0f,   140.0f, 0.7f, "ms", {}, "Gate release time in ms" },

        // Tone (10)
        { ids::toneOn,      "Tone Active",  "Tone", ParamKind::Bool,   0.0f,    1.0f,     1.0f,    1.0f, "",   {}, "Enable EQ & Air module" },
        { ids::eqCharacter, "EQ Character", "Tone", ParamKind::Choice, 0.0f,    7.0f,     0.0f,    1.0f, "",   eqCharacterChoices(), "8 voicing curves" },
        { ids::eqLowCut,    "Low Cut",      "Tone", ParamKind::Float,  20.0f,   250.0f,   85.0f,   0.5f, "Hz", {}, "High-pass filter cutoff Hz (cuts rumble/boom)" },
        { ids::eqHighCut,   "High Cut",     "Tone", ParamKind::Float,  6000.0f, 20000.0f, 18500.0f,0.5f, "Hz", {}, "Low-pass filter cutoff Hz" },
        { ids::eqLowGain,   "Low Gain",     "Tone", ParamKind::Float,  -12.0f,  12.0f,    0.0f,    1.0f, "dB", {}, "Low shelf warmth/mud cut around 180 Hz" },
        { ids::eqMidFreq,   "Mid Freq",     "Tone", ParamKind::Float,  250.0f,  5000.0f,  1400.0f, 0.45f,"Hz", {}, "Mid bell center frequency Hz" },
        { ids::eqMidGain,   "Mid Gain",     "Tone", ParamKind::Float,  -12.0f,  12.0f,    0.0f,    1.0f, "dB", {}, "Mid bell boost/cut dB" },
        { ids::eqMidQ,      "Mid Q",        "Tone", ParamKind::Float,  0.4f,    6.0f,     1.2f,    0.65f,"",   {}, "Mid bell bandwidth Q" },
        { ids::eqHighGain,  "High Gain",    "Tone", ParamKind::Float,  -12.0f,  12.0f,    1.5f,    1.0f, "dB", {}, "High shelf brightness around 5.5 kHz" },
        { ids::eqAir,       "Air",          "Tone", ParamKind::Float,  0.0f,    100.0f,   20.0f,   1.0f, "%",  {}, "Dynamic 12kHz sparkle that backs off before harshness" },

        // Dynamics (6)
        { ids::dynamicsOn,    "Dynamics Active", "Dynamics", ParamKind::Bool,   0.0f, 1.0f,   1.0f,  1.0f, "",  {}, "Enable compressor, glue, tape & exciter" },
        { ids::compCharacter, "Comp Character",  "Dynamics", ParamKind::Choice, 0.0f, 5.0f,   0.0f,  1.0f, "",  compCharacterChoices(), "Punch, Silk, Smooth, Warm, Dense, FET" },
        { ids::compAmount,    "Compressor",      "Dynamics", ParamKind::Float,  0.0f, 100.0f, 38.0f, 1.0f, "%", {}, "Primary compressor intensity %" },
        { ids::glueAmount,    "Glue",            "Dynamics", ParamKind::Float,  0.0f, 100.0f, 22.0f, 1.0f, "%", {}, "Second opto leveling stage %" },
        { ids::tapeAmount,    "Tape",            "Dynamics", ParamKind::Float,  0.0f, 100.0f, 15.0f, 1.0f, "%", {}, "Warmth & thickness tape saturation %" },
        { ids::exciterAmount, "Exciter",         "Dynamics", ParamKind::Float,  0.0f, 100.0f, 18.0f, 1.0f, "%", {}, "Upper-mid harmonic presence %" },

        // Space (12)
        { ids::spaceOn,       "Space Active",   "Space", ParamKind::Bool,   0.0f,   1.0f,   1.0f,  1.0f, "",  {}, "Enable reverb & delay" },
        { ids::reverbType,    "Reverb Type",    "Space", ParamKind::Choice, 0.0f,   13.0f,  1.0f,  1.0f, "",  reverbTypeChoices(), "14 reverb algorithms" },
        { ids::reverbMix,     "Reverb Mix",     "Space", ParamKind::Float,  0.0f,   100.0f, 18.0f, 1.0f, "%", {}, "Reverb wet mix %" },
        { ids::reverbTime,    "Reverb Time",    "Space", ParamKind::Float,  0.3f,   8.0f,   1.6f,  0.55f,"s", {}, "Reverb decay time in seconds" },
        { ids::reverbTone,    "Reverb Tone",    "Space", ParamKind::Float,  -100.0f,100.0f, 0.0f,  1.0f, "%", {}, "Reverb color: -100%=dark, +100%=bright" },
        { ids::delayOn,       "Delay Active",   "Space", ParamKind::Bool,   0.0f,   1.0f,   0.0f,  1.0f, "",  {}, "Enable tempo-synced stereo delay" },
        { ids::delaySyncDiv,  "Delay Sync",     "Space", ParamKind::Choice, 0.0f,   11.0f,  3.0f,  1.0f, "",  delaySyncChoices(), "Tempo division or Slap" },
        { ids::delayMix,      "Delay Mix",      "Space", ParamKind::Float,  0.0f,   100.0f, 14.0f, 1.0f, "%", {}, "Delay wet mix %" },
        { ids::delayFeedback, "Delay Feedback", "Space", ParamKind::Float,  0.0f,   85.0f,  28.0f, 1.0f, "%", {}, "Delay repeats %" },
        { ids::delayTone,     "Delay Tone",     "Space", ParamKind::Float,  -100.0f,100.0f, -15.0f,1.0f, "%", {}, "Delay filter: -100%=dark lo-fi, +100%=bright" },
        { ids::spaceDuck,     "Reverb Duck",    "Space", ParamKind::Float,  0.0f,   100.0f, 35.0f, 1.0f, "%", {}, "Ducks reverb tail while singing" },
        { ids::delayDuck,     "Delay Duck",     "Space", ParamKind::Float,  0.0f,   100.0f, 45.0f, 1.0f, "%", {}, "Ducks delay repeats while singing" },

        // FX (7)
        { ids::fxOn,         "FX Active",    "FX", ParamKind::Bool,   0.0f, 1.0f,   0.0f,  1.0f, "", {}, "Enable dual FX rack" },
        { ids::fx1Type,      "FX 1 Type",    "FX", ParamKind::Choice, 0.0f, 10.0f,  1.0f,  1.0f, "", fxTypeChoices(), "FX slot 1 algorithm" },
        { ids::fx1Amount,    "FX 1 Amount",  "FX", ParamKind::Float,  0.0f, 100.0f, 25.0f, 1.0f, "%",{}, "FX slot 1 mix/intensity %" },
        { ids::fx1PostSpace, "FX 1 +Space",  "FX", ParamKind::Bool,   0.0f, 1.0f,   0.0f,  1.0f, "", {}, "false=voice only, true=also affects Space tails" },
        { ids::fx2Type,      "FX 2 Type",    "FX", ParamKind::Choice, 0.0f, 10.0f,  0.0f,  1.0f, "", fxTypeChoices(), "FX slot 2 algorithm" },
        { ids::fx2Amount,    "FX 2 Amount",  "FX", ParamKind::Float,  0.0f, 100.0f, 0.0f,  1.0f, "%",{}, "FX slot 2 mix/intensity %" },
        { ids::fx2PostSpace, "FX 2 +Space",  "FX", ParamKind::Bool,   0.0f, 1.0f,   0.0f,  1.0f, "", {}, "false=voice only, true=also affects Space tails" }
    };
    return specs;
}

inline const ParamSpec* findSpec(const juce::String& paramId)
{
    for (const auto& spec : getAllSpecs())
    {
        if (paramId == spec.id)
            return &spec;
    }
    return nullptr;
}

inline float clampSpecValue(const ParamSpec& spec, float rawVal)
{
    if (! std::isfinite(rawVal))
        return spec.defaultVal;

    float v = std::clamp(rawVal, spec.minVal, spec.maxVal);
    if (spec.kind == ParamKind::Bool)
        return (v >= 0.5f) ? 1.0f : 0.0f;
    if (spec.kind == ParamKind::Choice)
        return std::round(v);
    return v;
}

inline int choiceIndexFromName(const ParamSpec& spec, const juce::String& text)
{
    const auto trimmed = text.trim();
    for (int i = 0; i < static_cast<int>(spec.choices.size()); ++i)
    {
        if (trimmed.equalsIgnoreCase(spec.choices[static_cast<size_t>(i)]))
            return i;
    }
    // Partial / relaxed aliases
    const auto lower = trimmed.toLowerCase();
    for (int i = 0; i < static_cast<int>(spec.choices.size()); ++i)
    {
        if (juce::String(spec.choices[static_cast<size_t>(i)]).toLowerCase().contains(lower))
            return i;
    }
    return -1;
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;
    params.reserve(getAllSpecs().size());

    for (const auto& s : getAllSpecs())
    {
        const juce::ParameterID pid { s.id, 1 };

        if (s.kind == ParamKind::Bool)
        {
            params.push_back(std::make_unique<juce::AudioParameterBool>(
                pid, s.name, s.defaultVal >= 0.5f));
        }
        else if (s.kind == ParamKind::Choice)
        {
            juce::StringArray arr;
            for (const char* opt : s.choices)
                arr.add(opt);

            params.push_back(std::make_unique<juce::AudioParameterChoice>(
                pid, s.name, arr, static_cast<int>(s.defaultVal)));
        }
        else
        {
            juce::NormalisableRange<float> range(s.minVal, s.maxVal, 0.0f, s.skewFactor);
            params.push_back(std::make_unique<juce::AudioParameterFloat>(
                pid, s.name, range, s.defaultVal,
                juce::AudioParameterFloatAttributes().withLabel(s.unit)));
        }
    }

    return { params.begin(), params.end() };
}

} // namespace voxcraft::params
