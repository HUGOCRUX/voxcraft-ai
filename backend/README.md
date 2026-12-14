# VoxCraft AI — Commercial Backend Proxy (Cloudflare Workers)

Este servidor proxy permite comercializar o **VoxCraft AI** sem expor as tuas chaves de API da OpenAI/Gemini/Claude dentro do binário do plugin.

## Deploy rápido

```bash
npm install -g wrangler
wrangler login
wrangler secret put OPENAI_API_KEY
# Opcional:
# wrangler secret put GEMINI_API_KEY
# wrangler secret put ANTHROPIC_API_KEY
wrangler deploy
```

Depois do deploy, no plugin:
1. Abre **AI Setup**
2. Seleciona **Custom Proxy / Cloudflare / Ollama**
3. Cola o URL `https://<teu-worker>.workers.dev/api/mix`
4. (Se ativares `REQUIRE_LICENSE = "true"`) introduz a License Key do cliente no campo API Key.
