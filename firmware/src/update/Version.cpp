#include "Version.h"
#include <cstdio>
#include <cstring>

bool parseVersion(const char* text, FwVersion& out) {
  if (!text) return false;
  int n = 0;
  FwVersion v;
  if (std::sscanf(text, "%d.%d.%d%n", &v.major, &v.minor, &v.patch, &n) != 3) return false;
  if (v.major < 0 || v.minor < 0 || v.patch < 0) return false;
  const char* plus = std::strchr(text + n, '+');
  if (plus) {
    unsigned long b = 0;
    if (std::sscanf(plus + 1, "%lu", &b) == 1) v.build = (uint32_t)b;
  }
  out = v;
  return true;
}

bool versionNewer(const char* candidate, const char* current) {
  FwVersion a, b;
  if (!parseVersion(candidate, a) || !parseVersion(current, b)) return false;
  if (a.major != b.major) return a.major > b.major;
  if (a.minor != b.minor) return a.minor > b.minor;
  if (a.patch != b.patch) return a.patch > b.patch;
  return a.build > b.build;
}
