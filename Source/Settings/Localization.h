#pragma once

#include "../Parameters.h"
#include <juce_core/juce_core.h>
#include <algorithm>
#include <array>
#include <atomic>

namespace voxcraft::i18n
{

enum class Lang
{
    PtPt = 0,
    PtBr = 1,
    En   = 2,
    Es   = 3,
    Fr   = 4,
    De   = 5,
    It   = 6
};

inline constexpr int kNumLanguages = 7;

enum class StrId
{
    // Header & Global
    guideTooltip = 0,
    savePresetTooltip,
    analyzeVoiceBtn,
    analyzeVoiceTooltip,
    autoGainBtn,
    autoGainTooltip,
    undoBtn,
    redoBtn,
    settingsBtn,
    bypassBtn,
    bypassTooltip,
    modeLiveTooltip,
    modeStudioTooltip,
    abTooltip,
    copyAbTooltip,
    favTooltip,
    presetSavePlaceholder,
    confirmOk,
    cancelShort,
    clipResetTooltip,

    // Monitor Tabs & HUD
    tabHome,
    tabTune,
    tabCleanup,
    tabTone,
    tabDyn,
    tabSpace,
    tabFx,
    tabVoice,
    backBtn,
    presetLoaded,

    // Hardware Bottom Console / Macro / Talk
    talkBtn,
    talkListening,
    talkThinking,
    talkListenMsg,
    talkTranscribeMsg,
    talkEmptyErr,

    // Mascot Capsule Moods
    moodTalk,
    moodAnalyze,
    moodThink,
    moodReady,
    moodActive,
    moodIdle,

    // Home AI Stage
    homeWelcome,
    homePromptHint,
    homeThinking,
    homeMixBtn,
    homeUndoBtn,
    homeDnaBtn,
    homeDnaNoSignal,
    homeStudioActive,
    homeCustomMix,
    homeOfflineReady,
    homeCloudReady,
    homeAiProcessing,
    homeErrPrefix,
    chipBgv,
    chipLeftEar,
    chipFixVoice,

    // Module Decks
    tuneAutoKey,
    tuneMotor,
    tuneKey,
    tuneScale,
    tuneVoice,
    tuneBendOct,
    tuneNotesOff,
    cleanEssesCaught,
    cleanGateLabel,
    cleanGateOpen,
    cleanGateClosed,
    cleanFocusHz,
    toneLowCut,
    toneHighCut,
    toneModeLbl,
    dynGrLabel,
    dynCompModeLbl,
    spaceRevLabel,
    spaceDelLabel,
    spaceDuckLabel,
    spaceModeLbl,
    spaceToneDark,
    spaceToneBright,
    fxSpaceToggle,

    // Voice DNA & Post-Recording Auto-Gain
    dnaTitle,
    dnaSpectralProfile,
    dnaStartBtn,
    dnaFinishBtn,
    dnaApplyKeyBtn,
    dnaResetBtn,
    dnaNoSignal,
    dnaStatReg,
    dnaStatKey,
    dnaStatStab,
    dnaStatTimb,
    dnaStatSnr,
    dnaStatPeaks,
    agTitle,
    agAnalyzeBtn,
    agFinishBtn,
    agApplyBtn,
    agResetBtn,
    agStatusIdle,
    agStatusMeasuring,
    agStatusReady,
    agMetricRawLufs,
    agMetricInTrim,
    agMetricOutTrim,
    agMetricEstFinal,

    // Preset Browser Modal
    pbTitle,
    pbSearchHint,
    pbCatAll,
    pbCatFav,
    pbCatUser,
    pbClose,
    pbEmpty,
    pbFavHint,

    // Quick Guide Modal
    guideTitle,
    guideStep1,
    guideStep2,
    guideStep3,
    guideStep4,
    guideStep5,
    guideClose,

    // Settings Modal (4 Tabs)
    setTitle,
    setTabAudio,
    setTabGain,
    setTabVisual,
    setTabAi,
    setSaveBtn,
    setCancelBtn,
    setDefaultEngine,
    set4xOs,
    setMuteTalk,
    setTalkSrc,
    setScanDur,
    setAutoKey,
    setTargetLufs,
    setTpCeil,
    setKeepGain,
    setBypassMatch,
    setRefA4,
    setTheme,
    setAnimQual,
    setWinSize,
    setTooltips,
    setUiLang,
    setAiProv,
    setApiKey,
    setModel,
    setProxyUrl,
    setFallback,
    setSpeechEng,
    setSpeechLang,
    setAutoSubmit,
    setShowBtn,

    kCount
};

inline std::atomic<int>& activeLangStorage() noexcept
{
    static std::atomic<int> lang { 0 };
    return lang;
}

inline void setActiveLanguage(int idx) noexcept
{
    activeLangStorage().store(std::clamp(idx, 0, kNumLanguages - 1), std::memory_order_relaxed);
}

inline int getActiveLanguage() noexcept
{
    return activeLangStorage().load(std::memory_order_relaxed);
}

inline const char* getLanguageDisplayName(int idx) noexcept
{
    static constexpr std::array<const char*, kNumLanguages> names {
        "Português (PT-PT)",
        "Português (PT-BR)",
        "English",
        "Español",
        "Français",
        "Deutsch",
        "Italiano"
    };
    return names[static_cast<size_t>(std::clamp(idx, 0, kNumLanguages - 1))];
}

inline const char* getLanguageIsoCode(int idx) noexcept
{
    static constexpr std::array<const char*, kNumLanguages> codes {
        "pt-PT", "pt-BR", "en-US", "es-ES", "fr-FR", "de-DE", "it-IT"
    };
    return codes[static_cast<size_t>(std::clamp(idx, 0, kNumLanguages - 1))];
}

inline const char* getWhisperLangCode(int idx) noexcept
{
    static constexpr std::array<const char*, kNumLanguages> codes {
        "pt", "pt", "en", "es", "fr", "de", "it"
    };
    return codes[static_cast<size_t>(std::clamp(idx, 0, kNumLanguages - 1))];
}

inline const std::array<const char*, kNumLanguages>& lookupTableRow(StrId id) noexcept
{
    static const std::array<std::array<const char*, kNumLanguages>, static_cast<size_t>(StrId::kCount)> table {{
        // 0..18 Header & Global (PT-PT, PT-BR, EN, ES, FR, DE, IT)
        { "Guia rápido de fluxo (Analisar -> Misturar -> Auto-Gain)",
          "Guia rápido de fluxo (Analisar -> Mixar -> Auto-Gain)",
          "Quick workflow guide (Analyze -> Mix -> Auto-Gain)",
          "Guía rápida de flujo (Analizar -> Mezclar -> Auto-Gain)",
          "Guide rapide (Analyser -> Mixer -> Auto-Gain)",
          "Schnell-Anleitung (Analyse -> Mix -> Auto-Gain)",
          "Guida rapida (Analizza -> Mix -> Auto-Gain)" },
        { "Guardar preset personalizado", "Salvar preset personalizado", "Save custom preset",
          "Guardar preset personalizado", "Enregistrer un preset", "Eigenes Preset speichern", "Salva preset personalizzato" },
        { "Analisar Voz", "Analisar Voz", "Analyze Voice", "Analizar Voz", "Analyser Voix", "Stimme Analys.", "Analizza Voce" },
        { "Abrir análise profunda de DNA Vocal & Auto-Gain",
          "Abrir análise profunda de DNA Vocal & Auto-Gain",
          "Open deep Voice DNA Analysis & Post-Recording Auto-Gain",
          "Abrir análisis profundo de ADN Vocal & Auto-Gain",
          "Ouvrir l'analyse ADN Vocal & Auto-Gain",
          "Tiefe Voice-DNA-Analyse & Auto-Gain öffnen",
          "Apri analisi profonda DNA Vocale & Auto-Gain" },
        { "AUTO-GAIN", "AUTO-GAIN", "AUTO-GAIN", "AUTO-GAIN", "AUTO-GAIN", "AUTO-GAIN", "AUTO-GAIN" },
        { "Auto-Gain Pós-Gravação: calibra o ganho ideal de toda a faixa",
          "Auto-Gain Pós-Gravação: calibra o ganho ideal de toda a faixa",
          "Post-Recording Auto-Gain: calibrates ideal gain across full track",
          "Auto-Gain Post-Grabación: calibra la ganancia ideal de toda la pista",
          "Auto-Gain Post-Prise : calibre le niveau sur toute la piste",
          "Post-Recording Auto-Gain: kalibriert Pegel über den gesamten Track",
          "Auto-Gain Post-Registrazione: calibra il guadagno sull'intera traccia" },
        { "Undo", "Desfazer", "Undo", "Deshacer", "Annuler", "Zurück", "Annulla" },
        { "Redo", "Refazer", "Redo", "Rehacer", "Rétablir", "Vor", "Ripeti" },
        { "Config", "Config", "Settings", "Ajustes", "Réglages", "Setup", "Opzioni" },
        { "BYPASS", "BYPASS", "BYPASS", "BYPASS", "BYPASS", "BYPASS", "BYPASS" },
        { "Comparar rapidamente o áudio original seco vs processado",
          "Comparar rapidamente o áudio original seco vs processado",
          "Quickly compare raw dry vocal vs processed mix",
          "Comparar rápidamente el audio seco original vs procesado",
          "Comparer rapidement la voix sèche et le mix traité",
          "Schnellvergleich zwischen trockenem und bearbeitetem Signal",
          "Confronta rapidamente voce originale vs elaborata" },
        { "LIVE (~30ms) para gravar em direto | Clica para mudar para STUDIO HQ",
          "LIVE (~30ms) para gravar ao vivo | Clique para mudar para STUDIO HQ",
          "LIVE (~30ms) for live tracking | Click to switch to STUDIO HQ",
          "LIVE (~30ms) para grabar en directo | Clic para cambiar a STUDIO HQ",
          "LIVE (~30ms) pour prise directe | Cliquer pour passer en STUDIO HQ",
          "LIVE (~30ms) für Direktaufnahme | Klick für STUDIO HQ",
          "LIVE (~30ms) per registrazione diretta | Clicca per STUDIO HQ" },
        { "STUDIO HQ (6x Overlaps + 4x OS) | Clica para mudar para LIVE",
          "STUDIO HQ (6x Overlaps + 4x OS) | Clique para mudar para LIVE",
          "STUDIO HQ (6x Overlap + 4x OS) | Click to switch to LIVE",
          "STUDIO HQ (6x Overlap + 4x OS) | Clic para cambiar a LIVE",
          "STUDIO HQ (6x Overlap + 4x OS) | Cliquer pour passer en LIVE",
          "STUDIO HQ (6x Overlap + 4x OS) | Klick für LIVE-Modus",
          "STUDIO HQ (6x Overlap + 4x OS) | Clicca per LIVE" },
        { "Alternar comparação A / B", "Alternar comparação A / B", "Switch A / B comparison slot",
          "Cambiar ranura A / B", "Basculer slot A / B", "A / B Vergleich wechseln", "Cambia slot A / B" },
        { "Copiar estado atual de A/B para o outro slot", "Copiar estado atual de A/B para o outro slot",
          "Copy active state into other A/B slot", "Copiar estado actual al otro slot A/B",
          "Copier l'état actif vers l'autre slot", "Aktiven Zustand in anderen Slot kopieren",
          "Copia stato attivo nell'altro slot A/B" },
        { "Marcar / remover preset dos Favoritos", "Favoritar / remover dos Favoritos", "Toggle preset Favorite star",
          "Añadir / quitar de Favoritos", "Ajouter / retirer des Favoris", "Als Favorit markieren",
          "Aggiungi / rimuovi dai Preferiti" },
        { "Nome do preset...", "Nome do preset...", "Preset name...", "Nombre del preset...", "Nom du preset...", "Preset-Name...", "Nome preset..." },
        { "OK", "OK", "OK", "OK", "OK", "OK", "OK" },
        { "X", "X", "X", "X", "X", "X", "X" },
        { "Clica para limpar indicador de clip", "Clique para limpar indicador de clip", "Click to clear clip LED",
          "Clic para limpiar indicador clip", "Cliquer pour réinitialiser le clip", "Klicken zum Clip-Reset",
          "Clicca per resettare il LED clip" },

        // Monitor Tabs & HUD
        { "HOME / IA", "HOME / IA", "HOME / AI", "INICIO / IA", "ACCUEIL / IA", "HOME / KI", "HOME / IA" },
        { "TUNE", "TUNE", "TUNE", "TUNE", "TUNE", "TUNE", "TUNE" },
        { "CLEANUP", "CLEANUP", "CLEANUP", "LIMPIEZA", "NETTOYAGE", "CLEANUP", "PULIZIA" },
        { "TONE", "TONE", "TONE", "TONO", "TON", "TONE", "TONO" },
        { "DYNAMICS", "DYNAMICS", "DYNAMICS", "DINÁMICA", "DYNAMIQUE", "DYNAMIK", "DINAMICA" },
        { "SPACE", "SPACE", "SPACE", "ESPACIO", "ESPACE", "RAUM", "SPAZIO" },
        { "FX", "FX", "FX", "FX", "FX", "FX", "FX" },
        { "VOZ/GAIN", "VOZ/GAIN", "VOICE/GAIN", "VOZ/GAIN", "VOIX/GAIN", "STIMME/GAIN", "VOCE/GAIN" },
        { "< VOLTAR", "< VOLTAR", "< BACK", "< VOLVER", "< RETOUR", "< ZURÜCK", "< INDIETRO" },
        { "PRESET CARREGADO", "PRESET CARREGADO", "PRESET LOADED", "PRESET CARGADO", "PRESET CHARGÉ", "PRESET GELADEN", "PRESET CARICATO" },

        // Talk
        { "TALK", "TALK", "TALK", "HABLAR", "PARLER", "TALK", "PARLA" },
        { "OUVINDO...", "OUVINDO...", "LISTENING...", "ESCUCHANDO...", "ÉCOUTE...", "HÖRT ZU...", "ASCOLTO..." },
        { "IA...", "IA...", "AI...", "IA...", "IA...", "KI...", "IA..." },
        { "A ouvir o teu microfone... Fala o que queres e carrega em TALK para terminar.",
          "Ouvindo seu microfone... Fale o que deseja e clique em TALK para terminar.",
          "Listening to mic... Speak your vocal mix request and click TALK when done.",
          "Escuchando tu micrófono... Di el sonido que quieres y pulsa HABLAR al terminar.",
          "Micro à l'écoute... Dites le mix voulu et cliquez sur PARLER à la fin.",
          "Mikrofon aktiv... Sprich deinen Wunsch und klicke danach auf TALK.",
          "Microfono in ascolto... Descrivi il mix vocale e premi PARLA al termine." },
        { "A transcrever comando de voz...", "Transcrevendo comando de voz...", "Transcribing voice command...",
          "Transcribiendo comando de voz...", "Transcription de la commande vocale...",
          "Sprachbefehl wird transkribiert...", "Trascrizione comando vocale..." },
        { "Não detetei voz. Fala claramente com TALK ativo ou grava pelo canal da DAW.",
          "Não detectei voz. Fale claramente com TALK ativo ou grave pelo canal da DAW.",
          "No voice detected. Speak clearly while TALK is active or check your DAW input.",
          "No se detectó voz. Habla claro con HABLAR activo o revisa la entrada DAW.",
          "Aucune voix détectée. Parlez clairement avec PARLER actif ou vérifiez l'entrée.",
          "Keine Stimme erkannt. Deutlich sprechen bei aktivem TALK oder Eingang prüfen.",
          "Nessuna voce rilevata. Parla chiaramente con PARLA attivo o controlla l'ingresso." },

        // Mascot Moods
        { "OUVINDO TALK...", "OUVINDO TALK...", "LISTENING TALK...", "ESCUCHANDO...", "ÉCOUTE VOIX...", "HÖRT TALK...", "ASCOLTO..." },
        { "ANÁLISE VOCAL...", "ANÁLISE VOCAL...", "VOICE SCAN...", "ANÁLISIS VOCAL...", "ANALYSE VOIX...", "STIMMANALYSE...", "ANALISI VOCALE..." },
        { "IA A MISTURAR...", "IA MIXANDO...", "AI MIXING...", "IA MEZCLANDO...", "IA MIXE...", "KI MIXT...", "IA MIXA..." },
        { "PRESET PRONTO", "PRESET PRONTO", "PRESET READY", "PRESET LISTO", "PRESET PRÊT", "PRESET BEREIT", "PRESET PRONTO" },
        { "VOZ ATIVA", "VOZ ATIVA", "VOICE ACTIVE", "VOZ ACTIVA", "VOIX ACTIVE", "STIMME AKTIV", "VOCE ATTIVA" },
        { "VOXBOT AI 4.0", "VOXBOT AI 4.0", "VOXBOT AI 4.0", "VOXBOT AI 4.0", "VOXBOT AI 4.0", "VOXBOT AI 4.0", "VOXBOT AI 4.0" },

        // Home AI Stage
        { "Carrega em TALK para falar, escolhe um atalho abaixo ou pede o estilo (ex: \"JVKE\", \"Bryant Barnes\", \"XXXTENTACION 2017\", \"só no ouvido esquerdo\").",
          "Clique em TALK para falar, escolha um atalho abaixo ou peça o estilo (ex: \"JVKE\", \"Bryant Barnes\", \"XXXTENTACION 2017\", \"só no ouvido esquerdo\").",
          "Click TALK to speak, pick a quick preset chip below, or type any artist/era/tweak (e.g. \"JVKE\", \"Bryant Barnes\", \"The Weeknd 2011\", \"left ear only\").",
          "Pulsa HABLAR para dictar, elige un acceso rápido o escribe tu pedido (ej: \"JVKE\", \"Bryant Barnes\", \"ROSALÍA\", \"solo oído izquierdo\").",
          "Cliquez sur PARLER pour dicter, choisissez un raccourci ou décrivez votre mix (ex : \"JVKE\", \"Bryant Barnes\", \"Ninho\", \"oreille gauche\").",
          "Klicke TALK zum Sprechen, wähle einen Schnellchip oder beschreibe deinen Mix (z.B. \"JVKE\", \"Bryant Barnes\", \"Billie 2019\", \"nur links\").",
          "Premi PARLA per dettare, scegli un preset rapido o scrivi uno stile (es: \"JVKE\", \"Bryant Barnes\", \"solo orecchio sinistro\")." },
        { "Pede cantor, era, mistura híbrida, pan ou fala com TALK...",
          "Peça cantor, era, mix híbrido, pan ou fale com TALK...",
          "Ask for artist, era, blend, pan or use TALK voice...",
          "Pide artista, era, mezcla híbrida, pan o usa HABLAR...",
          "Demandez un artiste, ère, fusion, pan ou utilisez PARLER...",
          "Künstler, Ära, Hybrid-Mix, Pan eingeben oder TALK nutzen...",
          "Chiedi artista, era, blend, pan o usa PARLA..." },
        { "A construir mistura personalizada para", "Construindo mix personalizada para", "Crafting custom vocal chain for",
          "Creando mezcla personalizada para", "Création du mix vocal pour", "Erstelle maßgeschneiderten Mix für",
          "Creazione catena vocale per" },
        { "MIX", "MIX", "MIX", "MEZCLA", "MIXER", "MIX", "MIX" },
        { "Undo IA", "Desfazer IA", "Undo AI", "Deshacer IA", "Annuler IA", "KI Zurück", "Annulla IA" },
        { "DNA Vocal & Auto-Gain ->", "DNA Vocal & Auto-Gain ->", "Voice DNA & Auto-Gain ->",
          "ADN Vocal & Auto-Gain ->", "ADN Vocal & Auto-Gain ->", "Voice-DNA & Auto-Gain ->", "DNA Vocale & Auto-Gain ->" },
        { "Dica: Carrega em 'Analisar Voz' para medir o teu DNA Vocal",
          "Dica: Clique em 'Analisar Voz' para medir seu DNA Vocal",
          "Tip: Click 'Analyze Voice' to scan your Voice DNA",
          "Consejo: Pulsa 'Analizar Voz' para medir tu ADN Vocal",
          "Astuce : Cliquez sur 'Analyser Voix' pour mesurer votre ADN Vocal",
          "Tipp: Klicke 'Stimme Analys.' für deinen Voice-DNA-Scan",
          "Consiglio: Clicca 'Analizza Voce' per misurare il tuo DNA Vocale" },
        { "ESTÚDIO VOCAL ATIVO", "ESTÚDIO VOCAL ATIVO", "VOCAL STUDIO ACTIVE", "ESTUDIO VOCAL ACTIVO",
          "STUDIO VOCAL ACTIF", "VOCAL-STUDIO AKTIV", "STUDIO VOCALE ATTIVO" },
        { "MISTURA IA TEMPORÁRIA *", "MIX IA TEMPORÁRIA *", "AI CUSTOM MIX *", "MEZCLA IA TEMPORAL *",
          "MIX IA TEMPORAIRE *", "TEMPORÄRER KI-MIX *", "MIX IA TEMPORANEO *" },
        { "MOTOR OFFLINE SMART 4.0  •  PRONTO", "MOTOR OFFLINE SMART 4.0  •  PRONTO", "OFFLINE SMART AI 4.0  •  READY",
          "MOTOR OFFLINE SMART 4.0  •  LISTO", "MOTEUR OFFLINE SMART 4.0  •  PRÊT", "OFFLINE SMART KI 4.0  •  BEREIT",
          "MOTORE OFFLINE SMART 4.0  •  PRONTO" },
        { "CLOUD AI + VOICE DNA  •  PRONTO", "CLOUD AI + VOICE DNA  •  PRONTO", "CLOUD AI + VOICE DNA  •  READY",
          "CLOUD AI + ADN VOCAL  •  LISTO", "CLOUD AI + ADN VOCAL  •  PRÊT", "CLOUD KI + VOICE-DNA  •  BEREIT",
          "CLOUD AI + DNA VOCALE  •  PRONTO" },
        { "A PROCESSAR CADEIA IA...", "PROCESSANDO CADEIA IA...", "PROCESSING AI CHAIN...", "PROCESANDO CADENA IA...",
          "TRAITEMENT CHAÎNE IA...", "KI-KETTE WIRD ERSTELLT...", "ELABORAZIONE CATENA IA..." },
        { "Erro IA: ", "Erro IA: ", "AI Error: ", "Error IA: ", "Erreur IA : ", "KI-Fehler: ", "Errore IA: " },
        { "BGV / Coro", "BGV / Coro", "BGV / Choir", "Coros / BGV", "Chœurs / BGV", "Chor / BGV", "Cori / BGV" },
        { "Ouvido Esq.", "Ouvido Esq.", "Left Ear", "Oído Izq.", "Oreille G.", "Links Ohr", "Orecchio Sx" },
        { "Melhorar Voz", "Melhorar Voz", "Fix My Vocal", "Mejorar Voz", "Améliorer Voix", "Stimme Opt.", "Migliora Voce" },

        // Module Decks
        { "Auto-Tom", "Auto-Tom", "Auto-Key", "Auto-Tono", "Auto-Ton", "Auto-Ton", "Auto-Tono" },
        { "MOTOR", "MOTOR", "ENGINE", "MOTOR", "MOTEUR", "ENGINE", "MOTORE" },
        { "TOM", "TOM", "KEY", "TONO", "TONALITÉ", "TONART", "TONALITÀ" },
        { "ESCALA", "ESCALA", "SCALE", "ESCALA", "GAMME", "SKALA", "SCALA" },
        { "VOZ", "VOZ", "VOICE", "VOZ", "VOIX", "STIMME", "VOCE" },
        { "OCTAVE BEND", "OCTAVE BEND", "OCTAVE BEND", "BEND OCTAVA", "BEND OCTAVE", "OKTAV-BEND", "BEND OTTAVA" },
        { "ESCALA PERSONALIZADA (Clica nas teclas para ativar/desativar notas)",
          "ESCALA PERSONALIZADA (Clique nas teclas para ativar/desativar notas)",
          "INTERACTIVE SCALE PIANO (Click keys to enable/bypass individual notes)",
          "PIANO DE ESCALA (Pulsa teclas para activar/desactivar notas)",
          "PIANO GAMME (Cliquez sur les touches pour activer/désactiver les notes)",
          "SKALEN-KLAVIER (Tasten klicken zum Aktivieren/Deaktivieren)",
          "PIANO SCALA (Clicca sui tasti per attivare/escludere le note)" },
        { "ESSES CORTADOS", "ESSES CORTADOS", "ESSES CAUGHT", "ESES CORTADAS", "SIBILANCES COUPÉES", "ZISCHLAUTE GEFILTERT", "SIBILANTI TAGLIATE" },
        { "GATE", "GATE", "GATE", "PUERTA", "GATE", "GATE", "GATE" },
        { "ABERTO", "ABERTO", "OPEN", "ABIERTO", "OUVERT", "OFFEN", "APERTO" },
        { "FECHADO", "FECHADO", "CLOSED", "CERRADO", "FERMÉ", "ZU", "CHIUSO" },
        { "FOCO", "FOCO", "FOCUS", "FOCO", "FOCUS", "FOKUS", "FOCUS" },
        { "CORTE GRAVES", "CORTE GRAVES", "LOW CUT", "CORTE GRAVES", "COUPE-BAS", "LOW CUT", "TAGLIO BASSI" },
        { "CORTE AGUDOS", "CORTE AGUDOS", "HIGH CUT", "CORTE AGUDOS", "COUPE-HAUT", "HIGH CUT", "TAGLIO ALTI" },
        { "CARÁTER EQ", "CARÁTER EQ", "MODE", "MODO EQ", "MODE EQ", "EQ MODUS", "MODO EQ" },
        { "REDUÇÃO DE GANHO", "REDUÇÃO DE GANHO", "GAIN REDUCTION", "REDUCCIÓN GANANCIA", "RÉDUCTION GAIN", "GAIN-REDUKTION", "RIDUZIONE GAIN" },
        { "MODO COMP", "MODO COMP", "COMP MODE", "MODO COMP", "MODE COMP", "KOMP MODUS", "MODO COMP" },
        { "REVERB", "REVERB", "REVERB", "REVERB", "RÉVERB", "HALL", "RIVERBERO" },
        { "DELAY", "DELAY", "DELAY", "DELAY", "DÉLAI", "DELAY", "DELAY" },
        { "DUCK", "DUCK", "DUCK", "DUCK", "DUCK", "DUCK", "DUCK" },
        { "MODO REVERB", "MODO REVERB", "MODE", "MODO REVERB", "MODE", "MODUS", "MODO" },
        { "ESCURO", "ESCURO", "DARK", "OSCURO", "SOMBRE", "DUNKEL", "SCURO" },
        { "BRILHANTE", "BRILHANTE", "BRIGHT", "BRILLANTE", "BRILLANT", "HELL", "BRILLANTE" },
        { "+ SPACE", "+ SPACE", "+ SPACE", "+ ESPACIO", "+ ESPACE", "+ RAUM", "+ SPAZIO" },

        // Voice DNA & Auto-Gain
        { "DNA VOCAL & DIAGNÓSTICO PROFUNDO", "DNA VOCAL & DIAGNÓSTICO PROFUNDO", "VOICE DNA & DEEP DIAGNOSTICS",
          "ADN VOCAL & DIAGNÓSTICO PROFUNDO", "ADN VOCAL & DIAGNOSTIC PROFOND", "VOICE-DNA & TIEFENDIAGNOSE",
          "DNA VOCALE & DIAGNOSTICA PROFONDA" },
        { "PERFIL ESPECTRAL (10 BANDAS)", "PERFIL ESPECTRAL (10 BANDAS)", "SPECTRAL DNA (10 BANDS)",
          "PERFIL ESPECTRAL (10 BANDAS)", "PROFIL SPECTRAL (10 BANDES)", "SPEKTRAL-DNA (10 BÄNDER)", "PROFILO SPETTRALE (10 BANDE)" },
        { "Analisar Voz", "Analisar Voz", "Analyze Voice", "Analizar Voz", "Analyser Voix", "Stimme Analys.", "Analizza Voce" },
        { "Concluir Análise", "Concluir Análise", "Finish Scan", "Finalizar Escaneo", "Terminer Analyse", "Scan Beenden", "Termina Analisi" },
        { "Aplicar Tom ao Tune", "Aplicar Tom ao Tune", "Apply Key to Tune", "Aplicar Tono a Tune",
          "Appliquer Ton au Tune", "Tonart anwenden", "Applica Tono a Tune" },
        { "Reset", "Reset", "Reset", "Reset", "Reset", "Reset", "Reset" },
        { "Sem sinal analisado", "Sem sinal analisado", "No vocal analyzed yet", "Sin señal analizada",
          "Aucun signal analysé", "Noch kein Signal analysiert", "Nessun segnale analizzato" },
        { "REGISTO & EXTENSÃO", "REGISTRO & EXTENSÃO", "REGISTER & RANGE", "REGISTRO & RANGO", "REGISTRE & ÉTENDUE", "STIMMLAGE & UMFANG", "REGISTRO & ESTENSIONE" },
        { "TOM DETETADO", "TOM DETECTADO", "DETECTED KEY", "TONO DETECTADO", "TONALITÉ DÉTECTÉE", "ERKANNTE TONART", "TONALITÀ RILEVATA" },
        { "ESTABILIDADE & VIB", "ESTABILIDADE & VIB", "STABILITY & VIB", "ESTABILIDAD & VIB", "STABILITÉ & VIB", "STABILITÄT & VIB", "STABILITÀ & VIB" },
        { "TIMBRE & CENTROID", "TIMBRE & CENTRÓIDE", "TIMBRE & CENTROID", "TIMBRE & CENTROIDE", "TIMBRE & CENTROÏDE", "KLANGFARBE", "TIMBRO & CENTROIDE" },
        { "RUÍDO DE SALA / SNR", "RUÍDO DE SALA / SNR", "ROOM NOISE / SNR", "RUIDO SALA / SNR", "BRUIT DE SALLE / SNR", "RAUMRAUSCHEN / SNR", "RUMORE SALA / SNR" },
        { "PICOS CRÍTICOS", "PICOS CRÍTICOS", "RESONANCE PEAKS", "PICOS CRÍTICOS", "PICS DE RÉSONANCE", "KRITISCHE SPITZEN", "PICCHI CRITICI" },

        { "AUTO-GAIN PÓS-GRAVAÇÃO (FAIXA COMPLETA)", "AUTO-GAIN PÓS-GRAVAÇÃO (FAIXA COMPLETA)",
          "POST-RECORDING FULL-TRACK AUTO-GAIN", "AUTO-GAIN POST-GRABACIÓN (PISTA COMPLETA)",
          "AUTO-GAIN POST-PRISE (PISTE COMPLÈTE)", "POST-RECORDING AUTO-GAIN (GESAMTER TRACK)",
          "AUTO-GAIN POST-REGISTRAZIONE (INTERA TRACCIA)" },
        { "Analisar Faixa (Auto-Gain)", "Analisar Faixa (Auto-Gain)", "Scan Track (Auto-Gain)",
          "Analizar Pista (Auto-Gain)", "Analyser Piste (Auto-Gain)", "Track Scannen (Auto-Gain)", "Analizza Traccia (Auto-Gain)" },
        { "Parar & Calibrar", "Parar & Calibrar", "Stop & Calibrate", "Parar & Calibrar",
          "Arrêter & Calibrer", "Stoppen & Kalibrieren", "Ferma & Calibra" },
        { "Aplicar Gain Ideal", "Aplicar Ganho Ideal", "Apply Ideal Gain", "Aplicar Ganancia Ideal",
          "Appliquer Gain Idéal", "Idealen Gain Anwenden", "Applica Gain Ideale" },
        { "Reset Gain", "Reset Gain", "Reset Gain", "Reset Gain", "Reset Gain", "Reset Gain", "Reset Gain" },
        { "Desligado: passa a música gravada ou canta com 'Analisar Faixa' ativo para medir.",
          "Desligado: toque a música gravada ou cante com 'Analisar Faixa' ativo para medir.",
          "Idle: play back your recorded vocal with 'Scan Track' active to calibrate.",
          "Inactivo: reproduce tu pista grabada con 'Analizar Pista' activo para calibrar.",
          "Inactif : lisez la piste enregistrée avec 'Analyser Piste' actif pour calibrer.",
          "Bereit: Spur abspielen mit 'Track Scannen' für volle Pegelkalibrierung.",
          "Inattivo: riproduci la voce registrata con 'Analizza Traccia' attivo per calibrare." },
        { "A medir voz ativa em toda a faixa... Clica em 'Parar & Calibrar' quando terminar!",
          "Medindo voz ativa em toda a faixa... Clique em 'Parar & Calibrar' ao terminar!",
          "Measuring active vocals across full track... Click 'Stop & Calibrate' when finished!",
          "Midiendo voz activa en toda la pista... Pulsa 'Parar & Calibrar' al terminar!",
          "Mesure des voix actives... Cliquez sur 'Arrêter & Calibrer' à la fin !",
          "Messe aktive Vocals über den Track... Danach 'Stoppen & Kalibrieren' klicken!",
          "Misurazione voce attiva... Premi 'Ferma & Calibra' al termine!" },
        { "Calibrado na faixa inteira sem pumping", "Calibrado na faixa inteira sem pumping",
          "Calibrated across full track (zero pumping)", "Calibrado en toda la pista sin bombeo",
          "Calibré sur toute la piste sans pompage", "Über kompletten Track kalibriert (ohne Pumpen)",
          "Calibrato sull'intera traccia senza pumping" },
        { "VOZ CRUA LUFS", "VOZ CRUA LUFS", "RAW VOCAL LUFS", "VOZ CRUDA LUFS", "VOIX BRUTE LUFS", "ROHVOCAL LUFS", "VOCE GREZZA LUFS" },
        { "GANHO ENTRADA IDEAL", "GANHO ENTRADA IDEAL", "IDEAL INPUT TRIM", "AJUSTE ENTRADA", "TRIM ENTRÉE IDÉAL", "EINGANGS-TRIM", "TRIM INGRESSO" },
        { "COMPENSAÇÃO SAÍDA", "COMPENSAÇÃO SAÍDA", "OUTPUT TRIM", "AJUSTE SALIDA", "TRIM SORTIE", "AUSGANGS-TRIM", "TRIM USCITA" },
        { "ALVO FINAL ESTIMADO", "ALVO FINAL ESTIMADO", "ESTIMATED TARGET", "OBJETIVO FINAL", "CIBLE FINALE", "ZIELPEGEL", "OBIETTIVO FINALE" },

        // Preset Browser
        { "BIBLIOTECA DE PRESETS", "BIBLIOTECA DE PRESETS", "PRESET LIBRARY", "BIBLIOTECA DE PRESETS",
          "BIBLIOTHÈQUE DE PRESETS", "PRESET-BIBLIOTHEK", "LIBRERIA PRESET" },
        { "Procurar artista, era, género...", "Buscar artista, era, gênero...", "Search artist, era, style...",
          "Buscar artista, era, estilo...", "Chercher artiste, ère, style...", "Suche Künstler, Ära, Stil...",
          "Cerca artista, era, stile..." },
        { "Todos", "Todos", "All", "Todos", "Tous", "Alle", "Tutti" },
        { "★ Favoritos", "★ Favoritos", "★ Favorites", "★ Favoritos", "★ Favoris", "★ Favoriten", "★ Preferiti" },
        { "Meus Presets", "Meus Presets", "My Presets", "Mis Presets", "Mes Presets", "Meine Presets", "Miei Preset" },
        { "Fechar", "Fechar", "Close", "Cerrar", "Fermer", "Schließen", "Chiudi" },
        { "Nenhum preset corresponde à pesquisa.", "Nenhum preset encontrado.", "No presets match your search.",
          "Ningún preset coincide.", "Aucun preset trouvé.", "Keine passenden Presets gefunden.", "Nessun preset trovato." },
        { "Clica na ★ para favoritar", "Clique na ★ para favoritar", "Click ★ to favorite", "Pulsa ★ para favorito",
          "Cliquer ★ pour favori", "★ klicken für Favorit", "Clicca ★ per preferito" },

        // Quick Guide
        { "GUIA RÁPIDO VOXCRAFT AI 4.0", "GUIA RÁPIDO VOXCRAFT AI 4.0", "VOXCRAFT AI 4.0 QUICK GUIDE",
          "GUÍA RÁPIDA VOXCRAFT AI 4.0", "GUIDE RAPIDE VOXCRAFT AI 4.0", "VOXCRAFT AI 4.0 SCHNELLSTART",
          "GUIDA RAPIDA VOXCRAFT AI 4.0" },
        { "1. MOTOR (Topo): STUDIO HQ para máxima qualidade; LIVE (~30ms) para gravar com retorno rápido.",
          "1. MOTOR (Topo): STUDIO HQ para máxima qualidade; LIVE (~30ms) para gravar com retorno rápido.",
          "1. ENGINE (Top): STUDIO HQ for max quality (6x overlap + 4x OS); LIVE (~30ms) for direct tracking.",
          "1. MOTOR (Arriba): STUDIO HQ para máxima calidad; LIVE (~30ms) para grabar en directo.",
          "1. MOTEUR (Haut) : STUDIO HQ pour qualité max ; LIVE (~30ms) pour prise directe.",
          "1. ENGINE (Oben): STUDIO HQ für maximale Qualität; LIVE (~30ms) für Direkt-Monitoring.",
          "1. MOTORE (Alto): STUDIO HQ per massima qualità; LIVE (~30ms) per registrazione diretta." },
        { "2. ANALISAR VOZ: Analisa o tom, alcance vocal, LUFS e ressonâncias; aplica o Tom em 1 clique.",
          "2. ANALISAR VOZ: Analisa o tom, alcance vocal, LUFS e ressonâncias; aplica o Tom em 1 clique.",
          "2. ANALYZE VOICE: Scans key, vocal range, LUFS & problem peaks; apply key in 1 click.",
          "2. ANALIZAR VOZ: Analiza tono, rango, LUFS y resonancias; aplica el tono en 1 clic.",
          "2. ANALYSER VOIX : Analyse tonalité, tessiture, LUFS et résonances en 1 clic.",
          "2. STIMME ANALYS.: Misst Tonart, Stimmumfang, LUFS & Resonanzen; Tonart per 1 Klick.",
          "2. ANALIZZA VOCE: Scansiona tonalità, estensione, LUFS e risonanze in 1 clic." },
        { "3. PEDIR OU FALAR (TALK): Carrega em TALK e pede um artista/era ou usa misturas híbridas (ex: JVKE + Bryant Barnes).",
          "3. PEDIR OU FALAR (TALK): Clique em TALK e peça um artista/era ou use mixes híbridos (ex: JVKE + Bryant Barnes).",
          "3. TYPE OR TALK: Hold/click TALK and ask for an artist, era, or hybrid (e.g. JVKE + Bryant Barnes).",
          "3. ESCRIBIR O HABLAR: Pulsa HABLAR y pide un artista, era o mezcla (ej: JVKE + Bryant Barnes).",
          "3. ÉCRIRE OU PARLER : Cliquez PARLER pour demander un artiste, ère ou fusion (ex : JVKE + Bryant Barnes).",
          "3. TIPPEN ODER TALK: Klicke TALK für Künstler, Ära oder Hybrid-Mix (z.B. JVKE + Bryant Barnes).",
          "3. SCRIVI O PARLA: Premi PARLA per chiedere artista, era o mix ibridi (es: JVKE + Bryant Barnes)." },
        { "4. AUTO-GAIN PÓS-GRAVAÇÃO: No separador VOZ/GAIN, analisa toda a gravação para nivelar o volume final sem pumping.",
          "4. AUTO-GAIN PÓS-GRAVAÇÃO: Na aba VOZ/GAIN, analise toda a gravação para nivelar o volume final sem pumping.",
          "4. POST-RECORDING AUTO-GAIN: In VOICE/GAIN, scan your full take for zero-pumping static loudness match.",
          "4. AUTO-GAIN POST-GRABACIÓN: En VOZ/GAIN, analiza toda la toma para nivelar el volumen sin bombeo.",
          "4. AUTO-GAIN POST-PRISE : Dans VOIX/GAIN, calibrez toute la prise sans effet de pompage.",
          "4. POST AUTO-GAIN: Im Tab STIMME/GAIN den kompletten Take ohne Pumpen auf Ziel-LUFS pegeln.",
          "4. AUTO-GAIN POST: In VOCE/GAIN calibra l'intera registrazione senza effetto pumping." },
        { "5. CONFIGURAÇÕES (⚙) & BYPASS: Muda idioma, 3 temas visuais, A4 (440/432Hz), e compara seco/processado no BYPASS.",
          "5. CONFIGURAÇÕES (⚙) & BYPASS: Mude idioma, 3 temas visuais, A4 (440/432Hz), e compare no BYPASS.",
          "5. SETTINGS (⚙) & BYPASS: Switch among 7 languages, 3 3D themes, A4 ref (440/432Hz), and compare via BYPASS.",
          "5. AJUSTES (⚙) & BYPASS: Cambia idioma (7), 3 temas 3D, A4 (440/432Hz), y compara con BYPASS.",
          "5. RÉGLAGES (⚙) & BYPASS : Changez parmi 7 langues, 3 thèmes 3D, A4 (440/432Hz), et comparez via BYPASS.",
          "5. SETUP (⚙) & BYPASS: Wähle 7 Sprachen, 3 3D-Themen, A4 (440/432Hz) und vergleiche mit BYPASS.",
          "5. OPZIONI (⚙) & BYPASS: Scegli tra 7 lingue, 3 temi 3D, A4 (440/432Hz) e confronta con BYPASS." },
        { "Fechar (ou clica em ?)", "Fechar (ou clique em ?)", "Close (or click ?)", "Cerrar (o clic en ?)", "Fermer (ou clic ?)", "Schließen", "Chiudi" },

        // Settings Modal
        { "DEFINIÇÕES DO VOXCRAFT AI 4.0", "CONFIGURAÇÕES DO VOXCRAFT AI 4.0", "VOXCRAFT AI 4.0 SETTINGS",
          "AJUSTES DE VOXCRAFT AI 4.0", "RÉGLAGES VOXCRAFT AI 4.0", "VOXCRAFT AI 4.0 EINSTELLUNGEN", "IMPOSTAZIONI VOXCRAFT AI 4.0" },
        { "Áudio & Motor", "Áudio & Motor", "Audio & Engine", "Audio & Motor", "Audio & Moteur", "Audio & Engine", "Audio & Motore" },
        { "Auto-Gain & Tom", "Auto-Gain & Tom", "Auto-Gain & Tuning", "Auto-Gain & Tono", "Auto-Gain & Ton", "Auto-Gain & Ton", "Auto-Gain & Tono" },
        { "Visual & Idioma", "Visual & Idioma", "Visual & Language", "Visual & Idioma", "Visuel & Langue", "Optik & Sprache", "Aspetto & Lingua" },
        { "IA & Voz (TALK)", "IA & Voz (TALK)", "AI & Voice (TALK)", "IA & Voz", "IA & Voix (PARLER)", "KI & Sprache", "IA & Voce" },
        { "Guardar Definições", "Salvar Configurações", "Save Settings", "Guardar Ajustes", "Enregistrer", "Speichern", "Salva Impostazioni" },
        { "Cancelar", "Cancelar", "Cancel", "Cancelar", "Annuler", "Abbrechen", "Annulla" },

        { "Motor Padrão:", "Motor Padrão:", "Default Engine:", "Motor por Defecto:", "Moteur par Défaut :", "Standard-Engine:", "Motore Predefinito:" },
        { "Usar 4x Oversampling em Tape & Exciter no modo Studio HQ", "Usar 4x Oversampling em Tape & Exciter no modo Studio HQ",
          "Use 4x Oversampling on Tape & Exciter in Studio HQ mode", "Usar 4x Oversampling en Tape & Exciter en Studio HQ",
          "Utiliser 4x Oversampling sur Tape & Exciter en Studio HQ", "4x Oversampling für Tape & Exciter im Studio HQ",
          "Usa 4x Oversampling su Tape & Exciter in Studio HQ" },
        { "Silenciar retorno de voz enquanto TALK está ativo", "Silenciar retorno de voz enquanto TALK está ativo",
          "Mute monitor output while TALK microphone is listening", "Silenciar retorno de voz mientras HABLAR está activo",
          "Couper le monitoring pendant que PARLER écoute", "Monitoring stummschalten während TALK aktiv ist",
          "Silenzia il monitoring mentre PARLA è in ascolto" },
        { "Captura de Voz (TALK):", "Captura de Voz (TALK):", "TALK Input Source:", "Fuente de Voz:", "Source Micro :", "TALK Quelle:", "Sorgente Voce:" },
        { "Duração Análise:", "Duração Análise:", "Voice Scan Length:", "Duración Escaneo:", "Durée Analyse :", "Scan-Dauer:", "Durata Analisi:" },
        { "Aplicar automaticamente o Tom detetado ao concluir análise", "Aplicar automaticamente o Tom detectado ao concluir análise",
          "Auto-apply detected key & scale when Voice Scan finishes", "Aplicar automáticamente tono al terminar análisis",
          "Appliquer auto la tonalité détectée après l'analyse", "Erkannte Tonart automatisch auf Tune anwenden",
          "Applica automaticamente la tonalità dopo l'analisi" },

        { "Volume Alvo Auto-Gain:", "Volume Alvo Auto-Gain:", "Auto-Gain Target LUFS:", "Volumen Objetivo:", "Niveau Cible LUFS :", "Auto-Gain Zielpegel:", "Livello Target LUFS:" },
        { "Teto True-Peak Limiter:", "Teto True-Peak Limiter:", "True-Peak Ceiling:", "Techo True-Peak:", "Plafond True-Peak :", "True-Peak Limit:", "Limite True-Peak:" },
        { "Manter calibração Auto-Gain ao trocar presets", "Manter calibração Auto-Gain ao trocar presets",
          "Keep calibrated Auto-Gain trim when switching presets", "Mantener calibración Auto-Gain al cambiar presets",
          "Conserver le calibrage Auto-Gain au changement de preset", "Auto-Gain Kalibrierung beim Presetwechsel behalten",
          "Mantieni calibrazione Auto-Gain al cambio preset" },
        { "Equalizar volume do BYPASS para comparação justa", "Equalizar volume do BYPASS para comparação justa",
          "Loudness-match BYPASS output for fair A/B comparison", "Igualar volumen del BYPASS para comparación justa",
          "Égaliser le volume du BYPASS pour une comparaison juste", "BYPASS Lautstärke automatisch abgleichen",
          "Uniforma il volume in BYPASS per un confronto equo" },
        { "Afinação A4 Referência:", "Afinação A4 Referência:", "Reference Tuning A4:", "Afinación A4 Ref.:", "Référence A4 :", "Kammerton A4:", "Accordatura A4:" },

        { "Tema Visual 3D:", "Tema Visual 3D:", "3D Console Theme:", "Tema Visual 3D:", "Thème Console 3D :", "3D Konsolen-Thema:", "Tema Console 3D:" },
        { "Qualidade Animações:", "Qualidade Animações:", "Animation Smoothness:", "Fluidez Animaciones:", "Qualité Animations :", "Animationsrate:", "Qualità Animazioni:" },
        { "Tamanho da Janela:", "Tamanho da Janela:", "Window Size:", "Tamaño Ventana:", "Taille Fenêtre :", "Fenstergröße:", "Dimensione Finestra:" },
        { "Mostrar dicas (tooltips) nos controlos", "Mostrar dicas (tooltips) nos controles", "Show hover tooltips on controls",
          "Mostrar ayudas emergentes (tooltips)", "Afficher les infobulles", "Tooltips beim Überfahren anzeigen",
          "Mostra suggerimenti (tooltip) sui controlli" },
        { "Idioma do Plugin:", "Idioma do Plugin:", "Plugin Language:", "Idioma del Plugin:", "Langue du Plugin :", "Plugin-Sprache:", "Lingua del Plugin:" },

        { "Fornecedor IA:", "Fornecedor IA:", "AI Provider:", "Proveedor IA:", "Fournisseur IA :", "KI-Anbieter:", "Provider IA:" },
        { "API Key (Cloud/Voz):", "API Key (Cloud/Voz):", "API Key (Cloud/Speech):", "API Key (Cloud/Voz):", "Clé API (Cloud/Voix) :", "API Key (Cloud/Sprache):", "Chiave API (Cloud/Voce):" },
        { "Modelo IA (opcional):", "Modelo IA (opcional):", "AI Model (optional):", "Modelo IA (opcional):", "Modèle IA (optionnel) :", "KI-Modell (optional):", "Modello IA (opzionale):" },
        { "Custom Proxy URL:", "Custom Proxy URL:", "Custom Proxy URL:", "URL Proxy Personalizado:", "URL Proxy :", "Custom Proxy URL:", "URL Proxy:" },
        { "Usar Motor Offline se a Cloud falhar ou estiver sem rede", "Usar Motor Offline se a Cloud falhar ou estiver sem rede",
          "Fallback to built-in Smart Offline AI if Cloud fails", "Usar Motor Offline si falla la nube o no hay red",
          "Basculer sur le moteur hors-ligne si le Cloud échoue", "Bei Cloud-Fehler auf Offline Smart KI ausweichen",
          "Usa motore Offline Smart se il Cloud non risponde" },
        { "Motor Ditado (TALK):", "Motor Ditado (TALK):", "Speech Engine (TALK):", "Motor Dictado:", "Moteur Dictée :", "Spracherkennung:", "Motore Dettatura:" },
        { "Idioma do Microfone:", "Idioma do Microfone:", "Microphone Language:", "Idioma del Micrófono:", "Langue Micro :", "Mikrofon-Sprache:", "Lingua Microfono:" },
        { "Aplicar Mix IA automaticamente ao terminar de ditar", "Aplicar Mix IA automaticamente ao terminar de ditar",
          "Auto-submit AI Mix right after voice dictation", "Aplicar mezcla IA al terminar de dictar",
          "Lancer le Mix IA dès la fin de la dictée", "KI-Mix nach Spracheingabe automatisch ausführen",
          "Applica automaticamente il Mix IA dopo la dettatura" },
        { "Ver", "Ver", "Show", "Ver", "Voir", "Zeigen", "Mostra" }
    }};

    const int row = std::clamp(static_cast<int>(id), 0, static_cast<int>(StrId::kCount) - 1);
    return table[static_cast<size_t>(row)];
}

inline juce::String tr(StrId id)
{
    const int lang = std::clamp(getActiveLanguage(), 0, kNumLanguages - 1);
    const char* raw = lookupTableRow(id)[static_cast<size_t>(lang)];
    return voxcraft::u8(raw);
}

inline juce::String trLang(StrId id, int langIdx)
{
    const int lang = std::clamp(langIdx, 0, kNumLanguages - 1);
    const char* raw = lookupTableRow(id)[static_cast<size_t>(lang)];
    return voxcraft::u8(raw);
}

} // namespace voxcraft::i18n
