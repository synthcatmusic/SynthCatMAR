# Localization

Planned runtime selector: English (default), Spanish (es-ES), Valencian (ca-ES-valencia). Use UTF-8 and stable language-neutral internal keys, IDs and parameter identifiers. Translate visible UI labels, tooltips, status/warning messages and accessibility labels; do not translate host-facing stable identifiers. Store the language preference persistently, allow runtime switching without changing DSP state, and fall back to English for missing strings. Plan for longer translations and test layout in all three languages. Full implementation belongs to Phase 10; do not claim localization before it exists.

Current v0.4.0 candidate: English UI only. Phase 4 display preferences are saved per instance but no language selector or translation catalog is implemented. Phase 10 remains the localization milestone.
