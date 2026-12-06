#pragma once
// Comparaison de versions de firmware (portable, testée sur PC).
// Format : « MAJ.MIN.CORR » suivi éventuellement de « +BUILD » (numéro de compilation
// de la pipeline GitHub). Exemples : « 0.2.0 », « 0.2.0+57 ». Tout autre suffixe est ignoré.
#include <cstdint>

struct FwVersion {
  int major = 0, minor = 0, patch = 0;
  uint32_t build = 0;
};

// Faux si le texte ne commence pas par trois nombres séparés par des points.
bool parseVersion(const char* text, FwVersion& out);
// « candidate » est-elle strictement plus récente que « current » ? Faux si l'une est illisible.
bool versionNewer(const char* candidate, const char* current);
