#pragma once
#include <map>
#include <string>
struct Preferences {
  std::map<std::string, int> data;
  bool begin(const char*, bool) { return true; }
  void getString(const char*, char*, int) {}
  void putString(const char*, const char*) {}
  int getInt(const char* k, int fallback) { return data.count(k) ? data[k] : fallback; }
  int putInt(const char* k, int v) {
    data[k] = v;
    return 4;
  }
};
