// microjit - bfjit: run a Brainfuck program compiled to native x86-64.
// usage: bfjit [file.bf]   (reads stdin when no file is given)
// Copyright (c) 2026 sohumor. SPDX-License-Identifier: MIT

#include "bfjit.hpp"

#include <cstdio>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

namespace {

int bf_get(void*) {
  int ch = std::getchar();
  return ch == EOF ? -1 : ch;
}

void bf_put(void*, int byte) { std::putchar(byte); }

}  // namespace

int main(int argc, char** argv) {
  std::string program;
  if (argc > 1) {
    std::ifstream f(argv[1], std::ios::binary);
    if (!f) {
      std::fprintf(stderr, "bfjit: cannot open '%s'\n", argv[1]);
      return 1;
    }
    program.assign(std::istreambuf_iterator<char>(f),
                   std::istreambuf_iterator<char>());
  } else {
    program.assign(std::istreambuf_iterator<char>(std::cin),
                   std::istreambuf_iterator<char>());
  }

  std::vector<uint8_t> cells(30000, 0);
  microjit::BfCtx ctx{cells.data(), cells.size(), bf_get, bf_put, nullptr};

  microjit::ExecRegion region(1 << 16);
  std::string error;
  microjit::BfFn fn = microjit::compile_bf(region, program, &error);
  if (fn == nullptr) {
    std::fprintf(stderr, "bfjit: %s\n", error.c_str());
    return 1;
  }
  fn(&ctx);
  return 0;
}