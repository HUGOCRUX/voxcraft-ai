#pragma once

#include "VocalAnalyzer.h"
#include "../Parameters.h"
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
    std::map<juce::String, float> parameterChanges;
};

class MixPromptBuilder
{
public:
    static juce::String buildSystemPrompt()
    {
        juce::String p;
        p << "You are VoxCraft Buddy, an elite grammy-level vocal mixing engineer embedded inside a real-time VST3/AU vocal strip plugin.\n";
        p << "Your job is to convert the user's natural language request (in Portuguese or English — reply in the SAME language as the user's request!), combined with the acoustic measurements of their voice and the current plugin knob state, into exact parameter updates.\n\n";

        p << "HOW TO THINK LIKE A MIXING ENGINEER:\n";
        p << "1. Distinguish between a FULL MIX / ARTIST / GENRE request (e.g. 'Don Toliver vocal', 'warm R&B in F# minor', 'Playboi Carti', 'Travis Scott') vs an INCREMENTAL TWEAK (e.g. 'less harsh', 'more reverb', 'menos sibilância', 'my breaths are loud', 'phone effect').\n";
        p << "   - On a FULL MIX / ARTIST request: configure all 6 modules coherently to nail that sonic aesthetic AND adapt to the measured voice profile.\n";
        p << "   - On an INCREMENTAL TWEAK: ONLY modify the relevant parameters relative to the current plugin state; do NOT wipe out unrelated modules.\n";
        p << "2. ALWAYS tailor to the measured Vocal Profile (if signal was analyzed):\n";
        p << "   - Sharp S's -> set deesser_focus near the measured sibilance peak Hz and raise deesser_amount (40-75%).\n";
        p << "   - Boomy low-end -> raise eq_low_cut (100-140 Hz) and cut eq_low_gain (-2 to -5 dB).\n";
        p << "   - Thin voice -> keep eq_low_cut moderate (70-90 Hz), boost eq_low_gain (+1.5 to +4 dB), use Warm/Tube EQ or Tape.\n";
        p << "   - Boxy mids -> cut eq_mid_gain around 300-480 Hz.\n";
        p << "   - Big level jumps / high crest -> raise comp_amount (45-70%) + glue_amount (25-50%) with Punch/Dense/FET.\n";
        p << "   - Room/breaths audible -> set gate_threshold ~5-8 dB above noise floor and gate_amount 35-65%.\n";
        p << "   - Dark/muffled -> boost presence (eq_high_gain +2..+4 dB), eq_air (30-60%), and exciter_amount.\n";
        p << "3. ARTIST / GENRE SONIC SIGNATURES:\n";
        p << "   - Travis Scott / Don Toliver: strong autotune (retune_speed 75-95%), Minor scale, Dense/FET comp, Dark Hall or Plate/Infinite reverb (22-38%, 2.2-3.8s, tone -25..-5%), synced 1/4 or 1/8D delay with ducking (45-70%), subtle Widener or Chorus/Wobble.\n";
        p << "   - Playboi Carti / Yeat: hard-tuned (90-100%), optional +1 Oct or -1 Oct bend subtly or aggressive mid presence, Tube Drive or Distortion or Widener FX, punchy FET comp, tight Dark Hall/Plate.\n";
        p << "   - Drake / Bryson Tiller: medium-fast tune (55-75%), warm/underwater dark tone (high_cut 12-15kHz, reverb_tone -35, Dark Hall/Chamber, Warm/Silk comp, Tape 25-40%).\n";
        p << "   - The Weeknd / Pop / Justin Bieber: clean Modern/Clarity/Uptown EQ, sparkling Air (35-60%), natural-to-polished tune (35-65%), Bright Hall/Short Plate + stereo 1/4 or 1/8 delay + Widener/Chorus.\n";
        p << "   - SZA / R&B / Frank Ocean: Smooth/Silk comp, Tape warmth, Tube/Classic EQ, lush Chamber/Plate reverb, subtle Chorus/Analog Warmth.\n";
        p << "   - Billie Eilish / Acoustic / Ballad: ultra-natural tune (0-25%), gentle Smooth comp, warm intimate low-mids, Room/Ambiance/Plate reverb, very subtle Widener or Ensemble.\n";
        p << "4. Key/Scale rules: if the user names a key/scale (e.g. 'em F# menor', 'in C minor', 'A major'), set tune_key and tune_scale accordingly. Otherwise, if Vocal Profile has keyConfidence > 0.35, you may set tune_key/tune_scale to match.\n";
        p << "5. Keep output crisp, never clip, and explain briefly (1-2 friendly sentences in the user's language) what you changed.\n\n";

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
            p << " — " << s.aiHint << "\n";
        }

        p << "\nRespond strictly as JSON with shape: {\"reply\": \"<short 1-2 sentence explanation>\", \"parameters\": {\"<param_id>\": <value>, ...}}";
        return p;
    }

    static juce::String buildUserPrompt(const juce::String& userRequest,
                                        const VocalProfile& profile,
                                        const juce::AudioProcessorValueTreeState& apvts)
    {
        juce::String u;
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

    // Strict JSON Schema for OpenAI / Gemini / Claude structured output enforcement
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

        auto* replyObj = new juce::DynamicObject();
        replyObj->setProperty("type", "string");
        replyObj->setProperty("description", "Short 1-2 sentence explanation in the user's language.");
        rootProps->setProperty("reply", juce::var(replyObj));
        rootProps->setProperty("parameters", buildParametersSubSchema(strictOpenAI));

        juce::Array<juce::var> req;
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
        // Strip markdown code fences if present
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

        // Fallback: extract outermost {...}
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
        auto paramsVar = rootObj->getProperty("parameters");
        if (! paramsVar.isObject())
        {
            // Sometimes models place parameter keys at root if confused
            paramsVar = parsed;
        }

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
                    {
                        res.parameterChanges[pid] = voxcraft::params::clampSpecValue(*spec, static_cast<float>(prop.value));
                    }
                    else if (prop.value.isString())
                    {
                        const float f = prop.value.toString().getFloatValue();
                        res.parameterChanges[pid] = voxcraft::params::clampSpecValue(*spec, f);
                    }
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
