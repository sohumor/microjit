// microjit tests - golden encodings: exact bytes for emitted instructions.
// Copyright (c) 2026 sohumor. SPDX-License-Identifier: MIT

#include "microjit/x64.hpp"

#include <cstdint>
#include <functional>
#include <stdexcept>
#include <vector>

#include "tiny_test.hpp"

using microjit::Assembler;
using microjit::Cc;
using microjit::ExecRegion;
using microjit::Label;
using microjit::Reg;

namespace {

constexpr Reg r0 = Reg::rax, r1 = Reg::rcx, r2 = Reg::rdx, r3 = Reg::rbx;
constexpr Reg r6 = Reg::rsi, r7 = Reg::rdi;
constexpr Reg r8 = Reg::r8, r9 = Reg::r9, r10 = Reg::r10, r11 = Reg::r11;
constexpr Reg r12 = Reg::r12, r13 = Reg::r13, r14 = Reg::r14, r15 = Reg::r15;

std::vector<uint8_t> encode(const std::function<void(Assembler&)>& emit) {
  ExecRegion region(4096);
  Assembler a(region);
  emit(a);
  a.finalize();
  return std::vector<uint8_t>(a.data(), a.data() + a.size());
}

void expect_code(const char* what,
                 const std::function<void(Assembler&)>& emit,
                 std::initializer_list<uint8_t> expected) {
  std::vector<uint8_t> got = encode(emit);
  std::vector<uint8_t> want(expected);
  if (got == want) return;
  std::string msg = std::string("encoding mismatch for ") + what + ": got";
  for (uint8_t b : got) {
    char buf[8];
    std::snprintf(buf, sizeof buf, " %02x", b);
    msg += buf;
  }
  msg += " want";
  for (uint8_t b : want) {
    char buf[8];
    std::snprintf(buf, sizeof buf, " %02x", b);
    msg += buf;
  }
  tinytest::current_failure().message = msg;
}

}  // namespace

TEST(golden_mov) {
  expect_code("mov rax, imm64",
              [](Assembler& a) { a.mov_r64_imm(r0, 0x1122334455667788ull); },
              {0x48, 0xB8, 0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11});
  expect_code("mov r8, imm64",
              [](Assembler& a) { a.mov_r64_imm(r8, 0xAABBCCDDull); },
              {0x49, 0xB8, 0xDD, 0xCC, 0xBB, 0xAA, 0x00, 0x00, 0x00, 0x00});
  expect_code("mov rax, imm32",
              [](Assembler& a) { a.mov_r64_imm32(r0, -1); },
              {0x48, 0xC7, 0xC0, 0xFF, 0xFF, 0xFF, 0xFF});
  expect_code("mov rax, rcx",
              [](Assembler& a) { a.mov_r64_r64(r0, r1); },
              {0x48, 0x89, 0xC8});
  expect_code("mov r9, r14",
              [](Assembler& a) { a.mov_r64_r64(r9, r14); },
              {0x4D, 0x89, 0xF1});
  expect_code("mov rax, [rbx+0x10]",
              [](Assembler& a) { a.mov_r64_m(r0, r3, 0x10); },
              {0x48, 0x8B, 0x43, 0x10});
  expect_code("mov rax, [r12+8]",
              [](Assembler& a) { a.mov_r64_m(r0, r12, 8); },
              {0x49, 0x8B, 0x44, 0x24, 0x08});
  expect_code("mov rax, [rbx+0x1000]",
              [](Assembler& a) { a.mov_r64_m(r0, r3, 0x1000); },
              {0x48, 0x8B, 0x83, 0x00, 0x10, 0x00, 0x00});
  expect_code("mov rax, [r13-1]",
              [](Assembler& a) { a.mov_r64_m(r0, r13, -1); },
              {0x49, 0x8B, 0x45, 0xFF});
  expect_code("mov [rbx+0x1000], rax",
              [](Assembler& a) { a.mov_m_r64(r3, 0x1000, r0); },
              {0x48, 0x89, 0x83, 0x00, 0x10, 0x00, 0x00});
  expect_code("lea rax, [rbx+0x10]",
              [](Assembler& a) { a.lea_r64_m(r0, r3, 0x10); },
              {0x48, 0x8D, 0x43, 0x10});
  expect_code("mov al, [rsi]",
              [](Assembler& a) { a.mov_r8_m8(r0, r6, 0); },
              {0x8A, 0x46, 0x00});
  expect_code("mov r9b, [rsi]",
              [](Assembler& a) { a.mov_r8_m8(r9, r6, 0); },
              {0x44, 0x8A, 0x4E, 0x00});
  expect_code("mov [rsi], al",
              [](Assembler& a) { a.mov_m8_r8(r6, 0, r0); },
              {0x88, 0x46, 0x00});
  expect_code("mov [rsi], dil",
              [](Assembler& a) { a.mov_m8_r8(r6, 0, r7); },
              {0x40, 0x88, 0x7E, 0x00});
  expect_code("movzx eax, [rsi]",
              [](Assembler& a) { a.movzx_r32_m8(r0, r6, 0); },
              {0x0F, 0xB6, 0x46, 0x00});
  expect_code("movzx rax, [r15]",
              [](Assembler& a) { a.movzx_r64_m8(r0, r15, 0); },
              {0x49, 0x0F, 0xB6, 0x47, 0x00});
}

TEST(golden_arith) {
  expect_code("add rax, rcx",
              [](Assembler& a) { a.add_r64_r64(r0, r1); },
              {0x48, 0x01, 0xC8});
  expect_code("sub r10, r11",
              [](Assembler& a) { a.sub_r64_r64(r10, r11); },
              {0x4D, 0x29, 0xDA});
  expect_code("and rax, rdx",
              [](Assembler& a) { a.and_r64_r64(r0, r2); },
              {0x48, 0x21, 0xD0});
  expect_code("or rax, rdx",
              [](Assembler& a) { a.or_r64_r64(r0, r2); },
              {0x48, 0x09, 0xD0});
  expect_code("xor rax, rax",
              [](Assembler& a) { a.xor_r64_r64(r0, r0); },
              {0x48, 0x31, 0xC0});
  expect_code("cmp rax, rdx",
              [](Assembler& a) { a.cmp_r64_r64(r0, r2); },
              {0x48, 0x39, 0xD0});
  expect_code("test rax, rax",
              [](Assembler& a) { a.test_r64_r64(r0, r0); },
              {0x48, 0x85, 0xC0});
  expect_code("add rax, 5",
              [](Assembler& a) { a.add_r64_imm(r0, 5); },
              {0x48, 0x83, 0xC0, 0x05});
  expect_code("add rax, 0x12345678",
              [](Assembler& a) { a.add_r64_imm(r0, 0x12345678); },
              {0x48, 0x81, 0xC0, 0x78, 0x56, 0x34, 0x12});
  expect_code("sub r13, 1",
              [](Assembler& a) { a.sub_r64_imm(r13, 1); },
              {0x49, 0x83, 0xED, 0x01});
  expect_code("and rax, 0x7F",
              [](Assembler& a) { a.and_r64_imm(r0, 0x7F); },
              {0x48, 0x83, 0xE0, 0x7F});
  expect_code("xor rax, -1",
              [](Assembler& a) { a.xor_r64_imm(r0, -1); },
              {0x48, 0x83, 0xF0, 0xFF});
  expect_code("cmp rax, 0x40",
              [](Assembler& a) { a.cmp_r64_imm(r0, 0x40); },
              {0x48, 0x83, 0xF8, 0x40});
  expect_code("add al, 5",
              [](Assembler& a) { a.add_r8_imm(r0, 5); },
              {0x80, 0xC0, 0x05});
  expect_code("add dil, 1",
              [](Assembler& a) { a.add_r8_imm(r7, 1); },
              {0x40, 0x80, 0xC7, 0x01});
  expect_code("sub al, 3",
              [](Assembler& a) { a.sub_r8_imm(r0, 3); },
              {0x80, 0xE8, 0x03});
  expect_code("inc rax",
              [](Assembler& a) { a.inc_r64(r0); },
              {0x48, 0xFF, 0xC0});
  expect_code("inc r15",
              [](Assembler& a) { a.inc_r64(r15); },
              {0x49, 0xFF, 0xC7});
  expect_code("dec rbx",
              [](Assembler& a) { a.dec_r64(r3); },
              {0x48, 0xFF, 0xCB});
  expect_code("inc byte [rsi]",
              [](Assembler& a) { a.incb_m(r6, 0); },
              {0xFE, 0x46, 0x00});
  expect_code("inc byte [r15]",
              [](Assembler& a) { a.incb_m(r15, 0); },
              {0x41, 0xFE, 0x47, 0x00});
  expect_code("dec byte [rbx+4]",
              [](Assembler& a) { a.decb_m(r3, 4); }, {0xFE, 0x4B, 0x04});
}

TEST(golden_control) {
  expect_code("push rbx",
              [](Assembler& a) { a.push_r64(r3); }, {0x53});
  expect_code("push r12",
              [](Assembler& a) { a.push_r64(r12); }, {0x41, 0x54});
  expect_code("pop r12",
              [](Assembler& a) { a.pop_r64(r12); }, {0x41, 0x5C});
  expect_code("pop rdi",
              [](Assembler& a) { a.pop_r64(r7); }, {0x5F});
  expect_code("call rax",
              [](Assembler& a) { a.call_r64(r0); }, {0xFF, 0xD0});
  expect_code("call r15",
              [](Assembler& a) { a.call_r64(r15); }, {0x41, 0xFF, 0xD7});
  expect_code("call -5",
              [](Assembler& a) { a.call_imm32(-5); },
              {0xE8, 0xFB, 0xFF, 0xFF, 0xFF});
  expect_code("jmp rax",
              [](Assembler& a) { a.jmp_r64(r0); }, {0xFF, 0xE0});
  expect_code("ret", [](Assembler& a) { a.ret(); }, {0xC3});
  expect_code("syscall", [](Assembler& a) { a.syscall(); }, {0x0F, 0x05});
  expect_code("int3", [](Assembler& a) { a.int3(); }, {0xCC});
  expect_code("nop x3", [](Assembler& a) { a.nop(3); },
              {0x90, 0x90, 0x90});
  expect_code("emit_bytes",
              [](Assembler& a) {
                const uint8_t raw[] = {0xAA, 0xBB, 0xCC};
                a.emit_bytes(raw, 3);
              },
              {0xAA, 0xBB, 0xCC});
  expect_code("shl rax, cl",
              [](Assembler& a) { a.shl_r64_cl(r0); }, {0x48, 0xD3, 0xE0});
  expect_code("shr rbx, cl",
              [](Assembler& a) { a.shr_r64_cl(r3); }, {0x48, 0xD3, 0xEB});
  expect_code("sar rax, cl",
              [](Assembler& a) { a.sar_r64_cl(r0); }, {0x48, 0xD3, 0xF8});
  expect_code("add byte [rsi], 5",
              [](Assembler& a) { a.addb_m_imm(r6, 0, 5); },
              {0x80, 0x46, 0x00, 0x05});
  expect_code("sub byte [rsi], 3",
              [](Assembler& a) { a.subb_m_imm(r6, 0, 3); },
              {0x80, 0x6E, 0x00, 0x03});
}

TEST(golden_labels) {
  // Backward patch: jcc to an already-bound label (target at offset 0,
  // branch ends at offset 7 -> rel = -7).
  expect_code("jcc backward",
              [](Assembler& a) {
                Label l = a.new_label();
                a.bind(l);
                a.nop();
                a.jcc(Cc::ne, l);
              },
              {0x90, 0x0F, 0x85, 0xF9, 0xFF, 0xFF, 0xFF});
  // Forward patch: jmp over a nop (target at offset 6, branch ends at 5).
  expect_code("jmp forward",
              [](Assembler& a) {
                Label l = a.new_label();
                a.jmp(l);
                a.nop();
                a.bind(l);
                a.ret();
              },
              {0xE9, 0x01, 0x00, 0x00, 0x00, 0x90, 0xC3});
  // Forward jcc landing right after the branch.
  expect_code("jcc forward",
              [](Assembler& a) {
                Label l = a.new_label();
                a.jcc(Cc::e, l);
                a.nop();
                a.bind(l);
                a.ret();
              },
              {0x0F, 0x84, 0x01, 0x00, 0x00, 0x00, 0x90, 0xC3});
}

TEST(error_small_region) {
  ExecRegion region(8);
  Assembler a(region);
  bool threw = false;
  try {
    for (int i = 0; i < 100; ++i) a.nop();
  } catch (const std::length_error&) {
    threw = true;
  }
  EXPECT_TRUE(threw);
}

TEST(error_unbound_label) {
  ExecRegion region(64);
  Assembler a(region);
  a.jmp(a.new_label());
  bool threw = false;
  try {
    a.finalize();
  } catch (const std::logic_error&) {
    threw = true;
  }
  EXPECT_TRUE(threw);
}

TEST(error_double_bind) {
  ExecRegion region(64);
  Assembler a(region);
  Label l = a.new_label();
  a.bind(l);
  bool threw = false;
  try {
    a.bind(l);
  } catch (const std::logic_error&) {
    threw = true;
  }
  EXPECT_TRUE(threw);
}