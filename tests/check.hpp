#pragma once
#include <stdexcept>
#include <cstdio>
#include <string>
inline int assertions=0, cases=0;
inline void verify(bool pass,const char* expr,const char* unit, int line) {
    ++assertions;
    if (!pass) throw std::runtime_error(std::string(unit)+"("+std::to_string(line)+"): "+expr);
}
#define CHECK(...) verify(bool((__VA_ARGS__)),#__VA_ARGS__,__FILE__,__LINE__)
#define RUN(test) do { test(); ++cases; std::printf("[ok] %s\n",#test); } while(false)
