// Environnement Arduino minimal pour les tests sur PC.
#pragma once
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>
#include <ctype.h>
#include <math.h>
#include <string>
#include <algorithm>
using std::min; using std::max;
#define PROGMEM
inline uint32_t& _fakeMillis(){ static uint32_t t=0; return t; }
inline uint32_t millis(){ return _fakeMillis(); }
inline uint32_t micros(){ return _fakeMillis()*1000; }
inline long random(long a, long b){ return b<=a ? a : a + (long)(rand() % (b-a)); }
inline long random(long b){ return random(0,b); }
template<class T,class L,class H> inline T constrain(T x,L lo,H hi){ return x<(T)lo?(T)lo:(x>(T)hi?(T)hi:x); }
class String {
 public:
  std::string s;
  String() {}
  String(const char* c): s(c?c:"") {}
  String(const std::string& x): s(x) {}
  String(int v): s(std::to_string(v)) {}
  const char* c_str() const { return s.c_str(); }
  unsigned length() const { return (unsigned)s.size(); }
  bool operator==(const String& o) const { return s==o.s; }
  bool operator==(const char* o) const { return s==o; }
  bool operator!=(const String& o) const { return s!=o.s; }
  String operator+(const String& o) const { return String(s+o.s); }
  String& operator+=(const String& o){ s+=o.s; return *this; }
  bool concat(const char* c){ s+=c; return true; }
  bool concat(const char* c, unsigned n){ s.append(c,n); return true; }
  bool concat(char c){ s+=c; return true; }
  bool reserve(unsigned n){ s.reserve(n); return true; }
  void toLowerCase(){ for(auto& c: s) c=tolower(c); }
  bool equalsIgnoreCase(const String& o) const { return strcasecmp(s.c_str(),o.s.c_str())==0; }
  char operator[](unsigned i) const { return s[i]; }
  std::string::const_iterator begin() const { return s.begin(); }
  std::string::const_iterator end() const { return s.end(); }
};
inline String operator+(const char* a, const String& b){ return String(std::string(a)+b.s); }
