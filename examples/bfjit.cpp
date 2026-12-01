// microjit - Brainfuck to native x86-64 JIT compiler.
// Copyright (c) 2026 sohumor. SPDX-License-Identifier: MIT

#include "bfjit.hpp"

#include <cstddef>

namespace microjit {

namespace {

// ABI argument registers (the compiled function takes a single BfCtx*).
#if defined(_WIN32)
constexpr Reg kArg1 = Reg::rcx;
constexpr Reg kArg2 = Reg::rdx;
#else
constexpr Reg kArg1 = Reg::rdi;
constexpr Reg kArg2 = Reg::rsi;
#endif

}  // namespace

BfFn compile_bf(ExecRegion& region, const std::string& program,
                std::string* error) {
  // Validate bracket balance first.
  int depth = 0;
  for (char c : program) {
    if (c == '[') {
      ++depth;
    } else if (c == ']') {
      if (--depth < 0) {
        if (error) *error = "unmatched ']'";
        return nullptr;
      }
    }
  }
  if (depth != 0) {
    if (error) *error = "unmatched '['";
    return nullptr;
  }

  Assembler a(region);

  // Prologue: preserve every callee-saved register we use. Five pushes keep
  // rsp 16-byte aligned at the call sites below (entry rsp is 8 mod 16).
  //   rbx = ctx, r12 = tape base, r13 = get(), r14 = put(), r15 = cell ptr
  a.push_r64(Reg::rbx);
  a.push_r64(Reg::r12);
  a.push_r64(Reg::r13);
  a.push_r64(Reg::r14);
  a.push_r64(Reg::r15);
  a.mov_r64_r64(Reg::rbx, kArg1);
  a.mov_r64_m(Reg::r12, Reg::rbx, static_cast<int32_t>(offsetof(BfCtx, cells)));
  a.mov_r64_m(Reg::r13, Reg::rbx, static_cast<int32_t>(offsetof(BfCtx, get)));
  a.mov_r64_m(Reg::r14, Reg::rbx, static_cast<int32_t>(offsetof(BfCtx, put)));
  a.mov_r64_r64(Reg::r15, Reg::r12);

  std::vector<std::pair<Label, Label>> loops;
  for (char c : program) {
    switch (c) {
      case '>':
        a.inc_r64(Reg::r15);
        break;
      case '<':
        a.dec_r64(Reg::r15);
        break;
      case '+':
        a.incb_m(Reg::r15, 0);
        break;
      case '-':
        a.decb_m(Reg::r15, 0);
        break;
      case '.': {
        // put(user, cell)
        a.movzx_r32_m8(Reg::rax, Reg::r15, 0);
        a.mov_r64_r64(kArg2, Reg::rax);
        a.mov_r64_r64(Reg::rax, Reg::r14);
        a.mov_r64_m(kArg1, Reg::rbx,
                    static_cast<int32_t>(offsetof(BfCtx, user)));
        a.call_r64(Reg::rax);
        break;
      }
      case ',': {
        // cell = get(user)
        a.mov_r64_r64(Reg::rax, Reg::r13);
        a.mov_r64_m(kArg1, Reg::rbx,
                    static_cast<int32_t>(offsetof(BfCtx, user)));
        a.call_r64(Reg::rax);
        a.mov_m8_r8(Reg::r15, 0, Reg::rax);
        break;
      }
      case '[': {
        Label head = a.new_label();
        Label tail = a.new_label();
        a.bind(head);
        a.movzx_r32_m8(Reg::rax, Reg::r15, 0);
        a.test_r64_r64(Reg::rax, Reg::rax);
        a.jcc(Cc::e, tail);
        loops.emplace_back(head, tail);
        break;
      }
      case ']': {
        auto [head, tail] = loops.back();
        loops.pop_back();
        a.jmp(head);
        a.bind(tail);
        break;
      }
      default:
        break;  // comments and anything else are ignored
    }
  }

  // Epilogue.
  a.pop_r64(Reg::r15);
  a.pop_r64(Reg::r14);
  a.pop_r64(Reg::r13);
  a.pop_r64(Reg::r12);
  a.pop_r64(Reg::rbx);
  a.ret();

  a.finalize();
  return region.as_function<BfFn>();
}

}  // namespace microjit