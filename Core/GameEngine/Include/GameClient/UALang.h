#pragma once

// UA build: the language of the texts, Ukrainian or English. It is read once at the start (UASettings_load) and stays
// for the whole run, because names of units and texts of windows are looked up when they are loaded.
// Only what is drawn on this computer depends on it: never compare such a text, never send it to other players and never
// use it in the logic of the match. So friends with different languages play together.
//
// A text in the code:   UA_T(L"<Ukrainian as \u04xx>", L"<English>")   gives the one to show.
//   - the same placeholders (%d, %ls) in the same order in both;
//   - English is often longer: leave room;
//   - not in a table outside of a function: it would be filled before the language is known.
// Texts with a label (windows, units): Ukrainian in generals.csf, English in generals_en.csf, see tools/language.

/// TRUE = English. Only UASettings_load writes it.
inline bool &UALang_englishFlag()
{
	static bool s_english = false;
	return s_english;
}

inline bool UALang_english() { return UALang_englishFlag(); }

inline const wchar_t *UA_T( const wchar_t *ukrainian, const wchar_t *english )
{
	return UALang_englishFlag() ? english : ukrainian;
}
