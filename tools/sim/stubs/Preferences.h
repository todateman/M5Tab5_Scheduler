// Preferences（NVS）の代わり。値は保存せず、常に既定値を返す
#pragma once

class Preferences {
public:
  bool begin(const char*, bool) { return true; }
  void end() {}
  bool getBool(const char*, bool def) { return def; }
  void putBool(const char*, bool) {}
};
