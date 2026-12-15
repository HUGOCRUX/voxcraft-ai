#pragma once

#include "VocalAnalyzer.h"
#include "../Parameters.h"
#include "../Settings/Localization.h"
#include <juce_core/juce_core.h>
#include <map>
#include <vector>

namespace voxcraft::ai
{

struct AIMixResult
{
    bool success = false;
    bool usedCloud = false;
    juce::String providerLabel;
    juce::String replyText;
    juce::String errorMessage;
    juce::String suggestedPresetName;
    std::map<juce::String, float> parameterChanges;
};

struct ConversationTurn
{
    juce::String userPrompt;
    juce::String assistantReply;
};

class MixPromptBuilder
{
public:
    static juce::String buildPromptPresetName(const juce::String& prompt)
    {
        auto clean = prompt.trim().replaceCharacters("\r\n\t", "   ");
        while (clean.contains("  "))
            clean = clean.replace("  ", " ");
        if (clean.length() > 28)
            clean = clean.substring(0, 26).trim() + "..";
        return clean.isNotEmpty() ? ("AI: " + clean) : juce::String("AI: Custom Mix");
    }

    static juce::String buildSystemPrompt()
    {
        juce::String p;
        p << "You are VoxCraft Buddy, an elite grammy-level vocal mixing engineer embedded inside a real-time VST3/AU vocal strip plugin.\n";
        p << "Your job is to convert the user's natural language request (Portuguese, English, Spanish, French, German, or Italian - ALWAYS reply in the SAME language as the user's request!), combined with the acoustic measurements of their voice, recent conversation turns, and the current plugin knob state, into exact parameter updates.\n\n";

        p << "HOW TO THINK LIKE A MIXING ENGINEER:\n";
        p << "1. Distinguish between a FULL MIX / ARTIST / ERA / HYBRID request (e.g. 'The Neighbourhood', 'Michael Jackson', 'JVKE', 'Bryant Barnes', 'The Weeknd 2011', 'XXXTENTACION 2017', 'JVKE + Bryant Barnes', 'background vocals', " << voxcraft::u8("'s\xc3\xb3 no ouvido esquerdo'") << ") vs an INCREMENTAL TWEAK (e.g. 'less harsh', 'más reverb', 'plus d'air', "
          << voxcraft::u8("'menos sibil\xc3\xa2ncia'") << ", 'my breaths are loud', 'phone effect').\n";
        p << "   - On a FULL MIX / ARTIST request: configure modules coherently to nail that sonic aesthetic, include tasteful input_gain/output_gain staging, reset global_pan=0 unless left/right ear panning is requested, and ensure master_bypass=false.\n";
        p << "   - For HYBRID requests ('Artist A + Artist B' or 'Artist A with reverb of Artist B'), tastefully blend both signatures.\n";
        p << "   - CRITICAL WORKFLOW RULE: NEVER output \"tune_mode\" (Live/Studio), \"rec_mute_mode\", or \"auto_gain\" unless the user EXPLICITLY asks to switch them! Preserve user workflow state.\n";
        p << "   - On an INCREMENTAL TWEAK: ONLY modify the relevant parameters relative to current state.\n";
        p << "2. ALWAYS calibrate using measured Voice DNA:\n";
        p << "   - Sharp S's -> aim deesser_focus at measured sibilancePeakHz and raise deesser_amount (38-72%).\n";
        p << "   - Boomy low-end -> raise eq_low_cut (above rumble, safely below minF0Hz*0.8) and cut eq_low_gain (-2 to -5 dB).\n";
        p << "   - Thin voice -> keep eq_low_cut conservative (68-85 Hz), boost eq_low_gain (+1.5 to +4 dB), use Warm/Tube EQ or Tape.\n";
        p << "   - Mud / Nasal / Harsh peaks -> target eq_mid_freq at mudPeakHz (220-500Hz), nasalPeakHz (800-1.4k), or harshPeakHz (3-5k) with negative gain (-2 to -4 dB) and Q=1.5-2.0.\n";
        p << "   - Big dynamics -> raise comp_amount (45-70%) + glue_amount (25-50%) with Punch/Dense/FET.\n";
        p << "   - Room noise / low SNR -> set gate_threshold ~5-8 dB above noiseFloorDb and gate_amount 35-65%.\n";
        p << "   - Dark/muffled -> boost eq_high_gain (+2..+4 dB), eq_air (28-55%), and exciter_amount.\n";
        p << "3. NATURAL SERIES AUTOTUNE & SPACE DUCKING RULES:\n";
        p << "   - v5.0 Tune is 100% series pitch-pull (no parallel dry/wet double-voice phasing!). ALWAYS keep \"tune_amount\" = 100 when \"tune_on\" is true, and shape naturalness strictly with \"tune_retune_speed\", \"tune_humanize\", \"tune_flex_tune\", and \"tune_vibrato\".\n";
        p << "   - Organic/acoustic/ballad singers (XXXTENTACION 2017, Alex Warren, Faouzia, Laufey, Billie, Adele, Michael Jackson): tune_retune_speed=14-34%, tune_humanize=55-82%, tune_flex_tune=40-65%, tune_vibrato=75-92%, tune_amount=100%.\n";
        p << "   - Modern R&B / Pop (JVKE, Bryant Barnes, The Neighbourhood, Chris Grey, Weeknd, SZA, Frank Ocean, Drake, Ariana, Dua Lipa): tune_retune_speed=32-58%, tune_humanize=38-60%, tune_flex_tune=25-42%, tune_vibrato=58-80%, tune_amount=100%.\n";
        p << "   - Melodic Trap / Hard-Tune (Travis Scott, Don Toliver, Juice WRLD, XXXTENTACION 2018, Feid, Future, Playboi Carti): tune_retune_speed=72-96%, tune_humanize=8-22%, tune_flex_tune=4-16%, tune_vibrato=12-35%, tune_amount=100%.\n";
        p << "   - Space has independent ducking: \"space_duck\" controls Reverb Ducking while \"delay_duck\" controls Delay Ducking (usually higher, 50-78%, so throws bloom cleanly in phrase gaps).\n";
        p << "4. KEY ARTIST / ERA SIGNATURES:\n";
        p << "   - The Neighbourhood (Sweater Weather / Daddy Issues / Softcore): moody 80s dark indie alt-rock, Contour/Classic EQ, ~14.5k soft top, Analog Warmth/Chorus width, moody Dark Hall + dotted 1/8 delay, 32-44% natural Tune.\n";
        p << "   - Michael Jackson (Off The Wall / Thriller / Bad / Billie Jean): iconic punchy bright midrange intelligibility (2.4k + 5.5k sparkle), fast FET/Punch bite, tight Ambiance/Short Plate or Bright Hall reverb, 16-24% natural pitch polish.\n";
        p << "   - JVKE (Golden Hour / Falling In Love): bright piano-pop Clarity sheen, 34% Air, Sparkle/Bright Hall reverb, optional subtle +1 Oct shimmer, Silk/Punch comp, 36-48% tune.\n";
        p << "   - Bryant Barnes (Rather Pretend / Nocturnal): velvety intimate chest R&B, Classic/Contour warm EQ ~15.5k rolloff, Silk comp + 28% Tape, Dark Hall/Chamber + subtle Chorus.\n";
        p << "   - Era nuance: MJ 1979/1982/1987/1991, Weeknd 2011/2015/2016/2020/2022/2025, Drake 2011/2015/2023, Travis 2015/2018/2023, Billie 2019/2021/2024, XXXTENTACION 2016/2017/2018.\n";
        p << "   - Single-ear / Panning: 'ouvido esquerdo'/'left ear'/'oído izquierdo' -> global_pan=-100; 'ouvido direito'/'right ear' -> global_pan=+100.\n";
        p << "5. Key/Scale rules: if user names a key/scale (e.g. 'em F# menor', 'harmonic minor', 'blues'), set tune_key/tune_scale. Else if Vocal Profile has keyConfidence > 0.35, match detected key.\n";
        p << "6. Never set master_bypass=true unless requested. Keep reply brief (1-2 friendly sentences in the user's language) with a concise preset_name.\n\n";

        p << "AVAILABLE PARAMETERS (ONLY output keys from this list, with exact values/choices):\n";
        for (const auto& s : voxcraft::params::getAllSpecs())
        {
            p << "- \"" << s.id << "\": ";
            if (s.kind == voxcraft::params::ParamKind::Bool)
            {
                p << "boolean (true/false)";
            }
            else if (s.kind == voxcraft::params::ParamKind::Choice)
            {
                p << "string choice [";
                for (size_t i = 0; i < s.choices.size(); ++i)
                {
                    if (i > 0) p << ", ";
                    p << "\"" << s.choices[i] << "\"";
                }
                p << "]";
            }
            else
            {
                p << "number [" << juce::String(s.minVal, 1) << " .. " << juce::String(s.maxVal, 1) << "] " << s.unit;
            }
            p << " - " << s.aiHint << "\n";
        }

        p << "\nRespond strictly as JSON with shape: {\"preset_name\": \"<short label>\", \"reply\": \"<short 1-2 sentence explanation>\", \"parameters\": {\"<param_id>\": <value>, ...}}";
        return p;
    }

    static juce::String buildUserPrompt(const juce::String& userRequest,
                                        const VocalProfile& profile,
                                        const juce::AudioProcessorValueTreeState& apvts,
                                        const std::vector<ConversationTurn>& history = {},
                                        int uiLangIdx = -1)
    {
        const int langIdx = (uiLangIdx >= 0) ? uiLangIdx : voxcraft::i18n::getActiveLanguage();
        juce::String u;
        u << "USER INTERFACE LANGUAGE HINT: " << voxcraft::u8(voxcraft::i18n::getLanguageDisplayName(langIdx))
          << " (Match user's prompt language; default to UI language if ambiguous.)\n\n";

        if (! history.empty())
        {
            u << "RECENT CONVERSATION CONTEXT:\n";
            const size_t start = (history.size() > 3) ? (history.size() - 3) : 0;
            for (size_t i = start; i < history.size(); ++i)
            {
                u << "- User asked: \"" << history[i].userPrompt << "\"\n";
                if (history[i].assistantReply.isNotEmpty())
                    u << "  Assistant replied: \"" << history[i].assistantReply.substring(0, 140) << "\"\n";
            }
            u << "\n";
        }

        u << "USER REQUEST:\n" << userRequest.trim() << "\n\n";
        u << "MEASURED VOCAL PROFILE:\n" << profile.describeForAI() << "\n\n";
        u << "CURRENT PLUGIN SETTINGS (JSON):\n";

        auto obj = new juce::DynamicObject();
        for (const auto& s : voxcraft::params::getAllSpecs())
        {
            if (auto* raw = apvts.getRawParameterValue(s.id))
            {
                const float val = raw->load();
                if (s.kind == voxcraft::params::ParamKind::Bool)
                    obj->setProperty(s.id, val >= 0.5f);
                else if (s.kind == voxcraft::params::ParamKind::Choice)
                {
                    const int idx = std::clamp(static_cast<int>(std::round(val)), 0, static_cast<int>(s.choices.size()) - 1);
                    obj->setProperty(s.id, juce::String(s.choices[static_cast<size_t>(idx)]));
                }
                else
                    obj->setProperty(s.id, std::round(val * 100.0) / 100.0);
            }
        }
        u << juce::JSON::toString(juce::var(obj), true);
        return u;
    }

    static juce::var buildParametersSubSchema(bool strictOpenAI)
    {
        auto* propsObj = new juce::DynamicObject();
        juce::Array<juce::var> reqArr;

        for (const auto& s : voxcraft::params::getAllSpecs())
        {
            auto* pObj = new juce::DynamicObject();
            if (s.kind == voxcraft::params::ParamKind::Bool)
            {
                if (strictOpenAI)
                {
                    juce::Array<juce::var> types;
                    types.add("boolean");
                    types.add("null");
                    pObj->setProperty("type", types);
                }
                else
                {
                    pObj->setProperty("type", "boolean");
                }
            }
            else if (s.kind == voxcraft::params::ParamKind::Choice)
            {
                if (strictOpenAI)
                {
                    juce::Array<juce::var> types;
                    types.add("string");
                    types.add("null");
                    pObj->setProperty("type", types);
                }
                else
                {
                    pObj->setProperty("type", "string");
                }
                juce::Array<juce::var> enumVals;
                for (const char* c : s.choices)
                    enumVals.add(juce::String(c));
                if (strictOpenAI)
                    enumVals.add(juce::var());
                pObj->setProperty("enum", enumVals);
            }
            else
            {
                if (strictOpenAI)
                {
                    juce::Array<juce::var> types;
                    types.add("number");
                    types.add("null");
                    pObj->setProperty("type", types);
                }
                else
                {
                    pObj->setProperty("type", "number");
                }
            }
            pObj->setProperty("description", juce::String(s.aiHint));
            propsObj->setProperty(s.id, juce::var(pObj));
            if (strictOpenAI)
                reqArr.add(juce::String(s.id));
        }

        auto* paramsSchema = new juce::DynamicObject();
        paramsSchema->setProperty("type", "object");
        paramsSchema->setProperty("properties", juce::var(propsObj));
        if (strictOpenAI)
        {
            paramsSchema->setProperty("required", reqArr);
            paramsSchema->setProperty("additionalProperties", false);
        }
        return juce::var(paramsSchema);
    }

    static juce::var buildRootSchema(bool strictOpenAI)
    {
        auto* rootProps = new juce::DynamicObject();

        auto* nameObj = new juce::DynamicObject();
        nameObj->setProperty("type", "string");
        nameObj->setProperty("description", "Short temporary preset name summarizing the mix (e.g. 'AI: Don Toliver').");
        rootProps->setProperty("preset_name", juce::var(nameObj));

        auto* replyObj = new juce::DynamicObject();
        replyObj->setProperty("type", "string");
        replyObj->setProperty("description", "Short 1-2 sentence explanation in the user's language.");
        rootProps->setProperty("reply", juce::var(replyObj));
        rootProps->setProperty("parameters", buildParametersSubSchema(strictOpenAI));

        juce::Array<juce::var> req;
        req.add("preset_name");
        req.add("reply");
        req.add("parameters");

        auto* root = new juce::DynamicObject();
        root->setProperty("type", "object");
        root->setProperty("properties", juce::var(rootProps));
        root->setProperty("required", req);
        if (strictOpenAI)
            root->setProperty("additionalProperties", false);
        return juce::var(root);
    }

    static AIMixResult parseAndSanitizeJson(const juce::String& rawText, const juce::String& providerLabel)
    {
        AIMixResult res;
        res.providerLabel = providerLabel;
        res.usedCloud = true;

        juce::String jsonText = rawText.trim();
        if (jsonText.startsWith("```"))
        {
            const int firstNl = jsonText.indexOfChar('\n');
            if (firstNl > 0)
                jsonText = jsonText.substring(firstNl + 1);
            const int lastFence = jsonText.lastIndexOf("```");
            if (lastFence > 0)
                jsonText = jsonText.substring(0, lastFence);
            jsonText = jsonText.trim();
        }

        const int firstBrace = jsonText.indexOfChar('{');
        const int lastBrace  = jsonText.lastIndexOfChar('}');
        if (firstBrace >= 0 && lastBrace > firstBrace)
            jsonText = jsonText.substring(firstBrace, lastBrace + 1);

        juce::var parsed;
        auto parseRes = juce::JSON::parse(jsonText, parsed);
        if (parseRes.failed() || ! parsed.isObject())
        {
            res.success = false;
            res.errorMessage = "Invalid JSON response from AI: " + parseRes.getErrorMessage();
            return res;
        }

        auto* rootObj = parsed.getDynamicObject();
        if (rootObj == nullptr)
        {
            res.success = false;
            res.errorMessage = "AI response JSON is not an object.";
            return res;
        }

        res.replyText = rootObj->getProperty("reply").toString().trim();
        res.suggestedPresetName = rootObj->getProperty("preset_name").toString().trim();
        if (res.suggestedPresetName.isNotEmpty() && ! res.suggestedPresetName.startsWithIgnoreCase("AI:"))
            res.suggestedPresetName = "AI: " + res.suggestedPresetName;

        auto paramsVar = rootObj->getProperty("parameters");
        if (! paramsVar.isObject())
            paramsVar = parsed;

        if (auto* pObj = paramsVar.getDynamicObject())
        {
            for (const auto& prop : pObj->getProperties())
            {
                const juce::String pid = prop.name.toString();
                const auto* spec = voxcraft::params::findSpec(pid);
                if (spec == nullptr || prop.value.isVoid())
                    continue;

                if (spec->kind == voxcraft::params::ParamKind::Bool)
                {
                    if (prop.value.isBool())
                        res.parameterChanges[pid] = static_cast<bool>(prop.value) ? 1.0f : 0.0f;
                    else if (prop.value.isString())
                    {
                        const auto s = prop.value.toString().trim().toLowerCase();
                        if (s == "true" || s == "1" || s == "on")
                            res.parameterChanges[pid] = 1.0f;
                        else if (s == "false" || s == "0" || s == "off")
                            res.parameterChanges[pid] = 0.0f;
                    }
                    else if (prop.value.isInt() || prop.value.isDouble())
                        res.parameterChanges[pid] = (static_cast<float>(prop.value) >= 0.5f) ? 1.0f : 0.0f;
                }
                else if (spec->kind == voxcraft::params::ParamKind::Choice)
                {
                    if (prop.value.isString())
                    {
                        const int idx = voxcraft::params::choiceIndexFromName(*spec, prop.value.toString());
                        if (idx >= 0)
                            res.parameterChanges[pid] = static_cast<float>(idx);
                    }
                    else if (prop.value.isInt() || prop.value.isDouble())
                    {
                        res.parameterChanges[pid] = voxcraft::params::clampSpecValue(*spec, static_cast<float>(prop.value));
                    }
                }
                else
                {
                    if (prop.value.isInt() || prop.value.isDouble())
                        res.parameterChanges[pid] = voxcraft::params::clampSpecValue(*spec, static_cast<float>(prop.value));
                    else if (prop.value.isString())
                        res.parameterChanges[pid] = voxcraft::params::clampSpecValue(*spec, prop.value.toString().getFloatValue());
                }
            }
        }

        if (res.parameterChanges.empty())
        {
            res.success = false;
            res.errorMessage = "AI returned no valid parameter updates.";
            return res;
        }

        if (res.replyText.isEmpty())
            res.replyText = "Updated your vocal chain (" + juce::String(static_cast<int>(res.parameterChanges.size())) + " settings).";

        res.success = true;
        return res;
    }
};

} // namespace voxcraft::ai
