// microjit - Brainfuck to native x86-64 JIT compiler (example library part).
// Copyright (c) 2026 sohumor. SPDX-License-Identifier: MIT
#pragma once

#include "microjit/x64.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace microjit {

// Runtime context passed to compiled Brainfuck programs. The callbacks
// receive the `user` pointer, so embedders can route I/O to their own state.
struct BfCtx {
  uint8_t* cells = nullptr;   // tape (caller-owned, zero-initialized)
  size_t cell_count = 0;
  int (*get)(void* user) = nullptr;        // next input byte, -1 on EOF
  void (*put)(void* user, int byte) = nullptr;
  void* user = nullptr;
};

using BfFn = void (*)(BfCtx*);

// Compiles a Brainfuck program to x86-64 machine code in `region`.
// Returns nullptr and fills `error` for invalid programs (unbalanced
// brackets). The program runs against the tape and callbacks in BfCtx.
BfFn compile_bf(ExecRegion& region, const std::string& program,
                std::string* error = nullptr);

}  // namespace microjit