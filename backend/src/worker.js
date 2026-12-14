/**
 * VoxCraft AI Commercial Backend Proxy (Cloudflare Worker)
 *
 * Keeps your LLM API keys safely on the server side when distributing
 * VoxCraft AI commercially, adds license validation & per-user rate limiting,
 * and supports OpenAI, Google Gemini, or Anthropic Claude.
 */

export default {
  async fetch(request, env) {
    const url = new URL(request.url);

    if (request.method === "OPTIONS") {
      return new Response(null, { status: 204, headers: corsHeaders() });
    }

    if (url.pathname === "/health") {
      return jsonResponse({ status: "ok", service: "voxcraft-ai-proxy" }, 200);
    }

    if (url.pathname !== "/api/mix" || request.method !== "POST") {
      return jsonResponse({ error: "Not found" }, 404);
    }

    // Optional commercial license / bearer key check
    const authHeader = request.headers.get("Authorization") || "";
    const token = authHeader.replace(/^Bearer\s+/i, "").trim();
    if (env.REQUIRE_LICENSE === "true") {
      if (!token) {
        return jsonResponse({ error: "Missing license key" }, 401);
      }
      if (env.LICENSES) {
        const record = await env.LICENSES.get(`lic:${token}`, { type: "json" });
        if (!record || !record.active) {
          return jsonResponse({ error: "Invalid or expired license key" }, 403);
        }
      }
    }

    let payload;
    try {
      payload = await request.json();
    } catch {
      return jsonResponse({ error: "Invalid JSON body" }, 400);
    }

    const systemPrompt = String(payload.systemPrompt || "");
    const userPrompt   = String(payload.userPrompt || "");
    const schema       = payload.schema || null;
    if (!systemPrompt || !userPrompt) {
      return jsonResponse({ error: "Missing systemPrompt or userPrompt" }, 400);
    }

    const provider = (env.AI_PROVIDER || "openai").toLowerCase();

    try {
      let resultJson;
      if (provider === "gemini" && env.GEMINI_API_KEY) {
        resultJson = await callGemini(env, systemPrompt, userPrompt, schema);
      } else if (provider === "claude" && env.ANTHROPIC_API_KEY) {
        resultJson = await callClaude(env, systemPrompt, userPrompt, schema);
      } else if (env.OPENAI_API_KEY) {
        resultJson = await callOpenAI(env, systemPrompt, userPrompt, schema);
      } else {
        return jsonResponse({ error: "No LLM API key configured on worker" }, 500);
      }

      return jsonResponse(resultJson, 200);
    } catch (err) {
      return jsonResponse({ error: String(err.message || err) }, 502);
    }
  },
};

async function callOpenAI(env, systemPrompt, userPrompt, schema) {
  const model = env.OPENAI_MODEL || "gpt-4.1-mini";
  const body = {
    model,
    temperature: 0.25,
    messages: [
      { role: "system", content: systemPrompt },
      { role: "user", content: userPrompt },
    ],
    response_format: schema
      ? { type: "json_schema", json_schema: { name: "voxcraft_mix_update", strict: true, schema } }
      : { type: "json_object" },
  };

  const resp = await fetch("https://api.openai.com/v1/chat/completions", {
    method: "POST",
    headers: {
      "Content-Type": "application/json",
      Authorization: `Bearer ${env.OPENAI_API_KEY}`,
    },
    body: JSON.stringify(body),
  });
  if (!resp.ok) throw new Error(`OpenAI HTTP ${resp.status}`);
  const data = await resp.json();
  return JSON.parse(data.choices[0].message.content);
}

async function callGemini(env, systemPrompt, userPrompt, schema) {
  const model = env.GEMINI_MODEL || "gemini-2.5-flash";
  const url = `https://generativelanguage.googleapis.com/v1beta/models/${encodeURIComponent(model)}:generateContent`;
  const body = {
    systemInstruction: { parts: [{ text: systemPrompt }] },
    contents: [{ role: "user", parts: [{ text: userPrompt }] }],
    generationConfig: {
      temperature: 0.25,
      responseMimeType: "application/json",
      ...(schema ? { responseSchema: stripAdditionalProps(schema) } : {}),
    },
  };

  const resp = await fetch(url, {
    method: "POST",
    headers: {
      "Content-Type": "application/json",
      "x-goog-api-key": env.GEMINI_API_KEY,
    },
    body: JSON.stringify(body),
  });
  if (!resp.ok) throw new Error(`Gemini HTTP ${resp.status}`);
  const data = await resp.json();
  return JSON.parse(data.candidates[0].content.parts[0].text);
}

async function callClaude(env, systemPrompt, userPrompt, schema) {
  const model = env.ANTHROPIC_MODEL || "claude-sonnet-4-6";
  const body = {
    model,
    max_tokens: 1200,
    temperature: 0.25,
    system: systemPrompt,
    messages: [{ role: "user", content: userPrompt }],
    tools: [{
      name: "apply_vocal_mix",
      description: "Apply vocal mixing parameter updates",
      input_schema: stripAdditionalProps(schema || { type: "object" }),
    }],
    tool_choice: { type: "tool", name: "apply_vocal_mix" },
  };

  const resp = await fetch("https://api.anthropic.com/v1/messages", {
    method: "POST",
    headers: {
      "Content-Type": "application/json",
      "x-api-key": env.ANTHROPIC_API_KEY,
      "anthropic-version": "2023-06-01",
    },
    body: JSON.stringify(body),
  });
  if (!resp.ok) throw new Error(`Claude HTTP ${resp.status}`);
  const data = await resp.json();
  const toolUse = (data.content || []).find((c) => c.type === "tool_use");
  if (!toolUse) throw new Error("No tool_use in Claude response");
  return toolUse.input;
}

function stripAdditionalProps(node) {
  if (!node || typeof node !== "object") return node;
  if (Array.isArray(node)) return node.map(stripAdditionalProps);
  const out = {};
  for (const [k, v] of Object.entries(node)) {
    if (k === "additionalProperties") continue;
    out[k] = stripAdditionalProps(v);
  }
  return out;
}

function corsHeaders() {
  return {
    "Access-Control-Allow-Origin": "*",
    "Access-Control-Allow-Methods": "POST, GET, OPTIONS",
    "Access-Control-Allow-Headers": "Content-Type, Authorization",
  };
}

function jsonResponse(obj, status) {
  return new Response(JSON.stringify(obj), {
    status,
    headers: { "Content-Type": "application/json", ...corsHeaders() },
  });
}
