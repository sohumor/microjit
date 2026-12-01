// microjit - a tiny x86-64 machine code assembler and executable memory
// runtime for runtime code generation.
// Copyright (c) 2026 sohumor. SPDX-License-Identifier: MIT
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace microjit {

// 64-bit general purpose registers, indexed by their 3-bit encoding.
enum class Reg : uint8_t {
  rax = 0, rcx, rdx, rbx, rsp, rbp, rsi, rdi,
  r8, r9, r10, r11, r12, r13, r14, r15,
};

// Jcc condition codes, indexed by their 4-bit encoding.
enum class Cc : uint8_t {
  o = 0x0, no = 0x1, b = 0x2, ae = 0x3, e = 0x4, ne = 0x5, be = 0x6, a = 0x7,
  s = 0x8, ns = 0x9, p = 0xA, np = 0xB, l = 0xC, ge = 0xD, le = 0xE, g = 0xF,
};

// A jump target. Created by Assembler::new_label(), bound with bind().
struct Label {
  size_t id = SIZE_MAX;
};

// A page-aligned block of readable, writable and executable memory.
// Move-only; frees the mapping on destruction.
class ExecRegion {
 public:
  ExecRegion() = default;
  explicit ExecRegion(size_t size);
  ExecRegion(ExecRegion&& other) noexcept;
  ExecRegion& operator=(ExecRegion&& other) noexcept;
  ~ExecRegion();
  ExecRegion(const ExecRegion&) = delete;
  ExecRegion& operator=(const ExecRegion&) = delete;

  bool valid() const { return base_ != nullptr; }
  uint8_t* data() { return base_; }
  const uint8_t* data() const { return base_; }
  size_t size() const { return size_; }

  // Interprets the buffer as a function pointer. The region must outlive
  // every call through the returned pointer.
  template <typename Fn>
  Fn as_function() const {
    return reinterpret_cast<Fn>(base_);
  }

 private:
  uint8_t* base_ = nullptr;
  size_t size_ = 0;
};

// Emits x86-64 machine code into an ExecRegion.
//
// Only 64-bit mode is supported. Addresses use [base + disp32] form; a
// displacement is always present and uses the disp8 encoding when it fits.
// Branches are relative-32 and patched when labels are bound, so both
// forward and backward jumps work. Throws std::length_error when the
// region is full and std::logic_error for unbound labels or other misuse.
class Assembler {
 public:
  explicit Assembler(ExecRegion& region);

  size_t size() const { return size_; }
  const uint8_t* data() const { return region_.data(); }
  ExecRegion& region() { return region_; }

  // -- data movement ---------------------------------------------------------
  void mov_r64_imm(Reg dst, uint64_t imm);       // B8+rd / REX.W
  void mov_r64_imm32(Reg dst, int32_t imm);      // C7 /0 (sign-extended)
  void mov_r64_r64(Reg dst, Reg src);            // 89 /r
  void mov_r64_m(Reg dst, Reg base, int32_t disp);   // 8B /r
  void mov_m_r64(Reg base, int32_t disp, Reg src);   // 89 /r
  void lea_r64_m(Reg dst, Reg base, int32_t disp);   // 8D /r
  void mov_r8_m8(Reg dst, Reg base, int32_t disp);   // 8A /r (dst = al..r15b)
  void mov_m8_r8(Reg base, int32_t disp, Reg src);   // 88 /r
  void movzx_r32_m8(Reg dst, Reg base, int32_t disp);  // 0F B6 /r
  void movzx_r64_m8(Reg dst, Reg base, int32_t disp);  // REX.W 0F B6 /r

  // -- arithmetic and logic ----------------------------------------------------
  void add_r64_r64(Reg dst, Reg src);  // 01 /r
  void sub_r64_r64(Reg dst, Reg src);  // 29 /r
  void and_r64_r64(Reg dst, Reg src);  // 21 /r
  void or_r64_r64(Reg dst, Reg src);   // 09 /r
  void xor_r64_r64(Reg dst, Reg src);  // 31 /r
  void cmp_r64_r64(Reg lhs, Reg rhs);  // 39 /r
  void test_r64_r64(Reg a, Reg b);     // 85 /r
  void add_r64_imm(Reg dst, int32_t imm);  // 83 /0 (imm8) or 81 /0
  void sub_r64_imm(Reg dst, int32_t imm);  // 83 /5 or 81 /5
  void and_r64_imm(Reg dst, int32_t imm);  // 83 /4 or 81 /4
  void or_r64_imm(Reg dst, int32_t imm);   // 83 /1 or 81 /1
  void xor_r64_imm(Reg dst, int32_t imm);  // 83 /6 or 81 /6
  void cmp_r64_imm(Reg lhs, int32_t imm);  // 83 /7 or 81 /7
  void add_r8_imm(Reg dst, int8_t imm);    // 80 /0 ib
  void sub_r8_imm(Reg dst, int8_t imm);    // 80 /5 ib
  void inc_r64(Reg r);  // FF /0
  void dec_r64(Reg r);  // FF /1
  void incb_m(Reg base, int32_t disp);     // FE /0 byte [base+disp]
  void decb_m(Reg base, int32_t disp);     // FE /1
  void addb_m_imm(Reg base, int32_t disp, int8_t imm);  // 80 /0 ib
  void subb_m_imm(Reg base, int32_t disp, int8_t imm);  // 80 /5 ib
  void shl_r64_cl(Reg r);  // D3 /4
  void shr_r64_cl(Reg r);  // D3 /5
  void sar_r64_cl(Reg r);  // D3 /7

  // -- control flow ------------------------------------------------------------
  void push_r64(Reg r);  // 50+rd
  void pop_r64(Reg r);   // 58+rd
  void call_r64(Reg r);  // FF /2
  void call_imm32(int32_t rel);  // E8 cd
  void jmp_r64(Reg r);   // FF /4
  void ret();            // C3
  void syscall();        // 0F 05
  void int3();           // CC
  void nop(size_t count = 1);  // 90 repeated

  Label new_label();
  void bind(Label l);
  void jmp(Label l);           // E9 rel32
  void jcc(Cc cc, Label l);    // 0F 8x rel32

  // Verifies that every label has been bound. Throws std::logic_error
  // otherwise; call before treating the region as executable code.
  void finalize();

  // -- misc ----------------------------------------------------------------------
  void emit_bytes(const uint8_t* bytes, size_t len);
  void emit_u8(uint8_t v);
  void emit_u32(uint32_t v);  // little-endian

 private:
  ExecRegion& region_;
  size_t size_ = 0;

  struct LabelState {
    bool bound = false;
    size_t offset = 0;
    std::vector<size_t> patch_sites;
  };
  std::vector<LabelState> labels_;

  void grow(size_t need);
  void ensure(size_t need);
  void emit_patch_site(Label l);  // reserves 4 bytes, records the site
  void check_label(Label l) const;
  void check_reg64(Reg r) const;
  void check_reg8(Reg r) const;
};

}  // namespace microjit