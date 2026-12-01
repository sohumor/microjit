// microjit tests - execute generated code and verify behavior.
// (x86-64 only: executing machine code requires an x86-64 CPU.)
// Copyright (c) 2026 sohumor. SPDX-License-Identifier: MIT

#include "microjit/x64.hpp"

#include <cstdint>
#include <functional>

#include "tiny_test.hpp"

#if defined(__x86_64__) || defined(_M_X64)

using microjit::Assembler;
using microjit::Cc;
using microjit::ExecRegion;
using microjit::Label;
using microjit::Reg;

namespace {

// ABI argument registers for the compiled functions.
#if defined(_WIN32)
constexpr Reg kArg1 = Reg::rcx;
constexpr Reg kArg2 = Reg::rdx;
#else
constexpr Reg kArg1 = Reg::rdi;
constexpr Reg kArg2 = Reg::rsi;
#endif

template <typename Fn>
Fn compile(const std::function<void(Assembler&)>& emit) {
  // Intentionally leaked: the returned function pointer must stay valid for
  // the lifetime of the test. (Tests are short-lived processes.)
  ExecRegion* region = new ExecRegion(1 << 16);
  Assembler a(*region);
  emit(a);
  a.finalize();
  return region->as_function<Fn>();
}

}  // namespace

TEST(exec_add) {
  auto fn = compile<int64_t (*)(int64_t, int64_t)>([](Assembler& a) {
    a.mov_r64_r64(Reg::rax, kArg1);
    a.add_r64_r64(Reg::rax, kArg2);
    a.ret();
  });
  EXPECT_EQ(fn(2, 3), 5);
  EXPECT_EQ(fn(-10, 4), -6);
  EXPECT_EQ(fn(1LL << 40, 1LL << 40), 2LL << 40);
}

TEST(exec_sum_loop) {
  // sum(n) = n + (n-1) + ... + 1
  auto fn = compile<int64_t (*)(int64_t)>([](Assembler& a) {
    a.xor_r64_r64(Reg::rax, Reg::rax);
    Label loop = a.new_label();
    Label done = a.new_label();
    a.test_r64_r64(kArg1, kArg1);
    a.jcc(Cc::e, done);
    a.bind(loop);
    a.add_r64_r64(Reg::rax, kArg1);
    a.dec_r64(kArg1);
    a.jcc(Cc::ne, loop);
    a.bind(done);
    a.ret();
  });
  EXPECT_EQ(fn(0), 0);
  EXPECT_EQ(fn(1), 1);
  EXPECT_EQ(fn(10), 55);
  EXPECT_EQ(fn(100), 5050);
}

TEST(exec_forward_backward_jumps) {
  // Count down from n to 0, returning the number of iterations. Uses a
  // forward jcc (to the exit) and a backward jmp (to the loop head).
  auto fn = compile<int64_t (*)(int64_t)>([](Assembler& a) {
    a.xor_r64_r64(Reg::rax, Reg::rax);
    Label top = a.new_label();
    Label done = a.new_label();
    a.bind(top);
    a.cmp_r64_imm(kArg1, 0);
    a.jcc(Cc::e, done);
    a.inc_r64(Reg::rax);
    a.dec_r64(kArg1);
    a.jmp(top);
    a.bind(done);
    a.ret();
  });
  EXPECT_EQ(fn(0), 0);
  EXPECT_EQ(fn(1), 1);
  EXPECT_EQ(fn(5), 5);
  EXPECT_EQ(fn(100), 100);
}

TEST(exec_memory_ops) {
  int64_t slot = 0;
  auto fn = compile<int64_t (*)(int64_t*, int64_t)>([](Assembler& a) {
    a.mov_m_r64(kArg1, 0, kArg2);
    a.mov_r64_m(Reg::rax, kArg1, 0);
    a.ret();
  });
  EXPECT_EQ(fn(&slot, 0x1234), 0x1234);
  EXPECT_EQ(slot, 0x1234);
}

TEST(exec_call_c_function) {
  // JIT calls a C function through a pointer; verifies the ABI dance.
  struct Helper {
    static int64_t scale(int64_t x) { return x * 7 + 3; }
  };
  auto fn = compile<int64_t (*)(int64_t)>([](Assembler& a) {
    a.mov_r64_imm(Reg::r11,
                  reinterpret_cast<uint64_t>(&Helper::scale));
    a.call_r64(Reg::r11);
    a.ret();
  });
  EXPECT_EQ(fn(1), 10);
  EXPECT_EQ(fn(5), 38);
  EXPECT_EQ(fn(-3), -18);
}

TEST(exec_shift_ops) {
  auto fn = compile<int64_t (*)(int64_t, int64_t)>([](Assembler& a) {
    a.mov_r64_r64(Reg::rax, kArg1);
    a.mov_r64_r64(Reg::rcx, kArg2);  // shift count register (caller-saved)
    a.shl_r64_cl(Reg::rax);
    a.ret();
  });
  EXPECT_EQ(fn(1, 4), 16);
  EXPECT_EQ(fn(0x1234, 8), 0x123400);
}

TEST(exec_preserves_callee_saved_registers) {
  // outer() fills rbx/r12-r15 with sentinels, calls the function under test,
  // then XORs the registers into rax. If the callee clobbers a callee-saved
  // register without restoring it, the checksum changes. Everything runs in
  // generated code, so no C ABI assumptions leak in.
  constexpr uint64_t s0 = 0x11111111ull;
  constexpr uint64_t s1 = 0x22222222ull;
  constexpr uint64_t s2 = 0x33333333ull;
  constexpr uint64_t s3 = 0x44444444ull;
  constexpr uint64_t s4 = 0x55555555ull;
  constexpr uint64_t want = s0 ^ s1 ^ s2 ^ s3 ^ s4;

  auto outer = compile<uint64_t (*)(void (*)())>([](Assembler& a) {
    a.push_r64(Reg::rbx);
    a.push_r64(Reg::r12);
    a.push_r64(Reg::r13);
    a.push_r64(Reg::r14);
    a.push_r64(Reg::r15);
    a.mov_r64_imm(Reg::rbx, s0);
    a.mov_r64_imm(Reg::r12, s1);
    a.mov_r64_imm(Reg::r13, s2);
    a.mov_r64_imm(Reg::r14, s3);
    a.mov_r64_imm(Reg::r15, s4);
    a.mov_r64_r64(Reg::r11, kArg1);
    a.call_r64(Reg::r11);
    a.mov_r64_r64(Reg::rax, Reg::rbx);
    a.xor_r64_r64(Reg::rax, Reg::r12);
    a.xor_r64_r64(Reg::rax, Reg::r13);
    a.xor_r64_r64(Reg::rax, Reg::r14);
    a.xor_r64_r64(Reg::rax, Reg::r15);
    a.pop_r64(Reg::r15);
    a.pop_r64(Reg::r14);
    a.pop_r64(Reg::r13);
    a.pop_r64(Reg::r12);
    a.pop_r64(Reg::rbx);
    a.ret();
  });

  // Heavy user of rbx/r12-r15 that restores them all.
  auto busy_good = compile<void (*)()>([](Assembler& a) {
    a.push_r64(Reg::rbx);
    a.push_r64(Reg::r12);
    a.push_r64(Reg::r13);
    a.push_r64(Reg::r14);
    a.push_r64(Reg::r15);
    a.mov_r64_imm32(Reg::rax, 1000);
    Label loop = a.new_label();
    a.bind(loop);
    a.xor_r64_r64(Reg::rbx, Reg::r12);
    a.add_r64_r64(Reg::r13, Reg::r14);
    a.inc_r64(Reg::r15);
    a.dec_r64(Reg::rax);
    a.jcc(Cc::ne, loop);
    a.pop_r64(Reg::r15);
    a.pop_r64(Reg::r14);
    a.pop_r64(Reg::r13);
    a.pop_r64(Reg::r12);
    a.pop_r64(Reg::rbx);
    a.ret();
  });

  // Same body without the save/restore: must be detected.
  auto busy_bad = compile<void (*)()>([](Assembler& a) {
    a.mov_r64_imm32(Reg::rax, 1000);
    Label loop = a.new_label();
    a.bind(loop);
    a.xor_r64_r64(Reg::rbx, Reg::r12);
    a.add_r64_r64(Reg::r13, Reg::r14);
    a.inc_r64(Reg::r15);
    a.dec_r64(Reg::rax);
    a.jcc(Cc::ne, loop);
    a.ret();
  });

  EXPECT_EQ(outer(busy_good), want);
  EXPECT_TRUE(outer(busy_bad) != want);
}
#endif  // x86-64
