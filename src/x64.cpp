// microjit - x86-64 machine code assembler and executable memory.
// Copyright (c) 2026 sohumor. SPDX-License-Identifier: MIT

#include "microjit/x64.hpp"

#include <cstring>
#include <stdexcept>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/mman.h>
#endif

namespace microjit {

// ---------------------------------------------------------------------------
// ExecRegion
// ---------------------------------------------------------------------------

ExecRegion::ExecRegion(size_t size) {
  if (size == 0) return;
#if defined(_WIN32)
  base_ = static_cast<uint8_t*>(
      VirtualAlloc(nullptr, size, MEM_COMMIT | MEM_RESERVE,
                   PAGE_EXECUTE_READWRITE));
#else
  void* p = MAP_FAILED;
#if defined(__APPLE__)
  // Apple Silicon enforces W^X: RWX mappings require MAP_JIT.
  p = mmap(nullptr, size, PROT_READ | PROT_WRITE | PROT_EXEC,
           MAP_PRIVATE | MAP_ANONYMOUS | MAP_JIT, -1, 0);
  if (p == MAP_FAILED)
    p = mmap(nullptr, size, PROT_READ | PROT_WRITE | PROT_EXEC,
             MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
#else
  p = mmap(nullptr, size, PROT_READ | PROT_WRITE | PROT_EXEC,
           MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
#endif
  if (p != MAP_FAILED) base_ = static_cast<uint8_t*>(p);
#endif
  if (base_ != nullptr) size_ = size;
}

ExecRegion::ExecRegion(ExecRegion&& other) noexcept
    : base_(other.base_), size_(other.size_) {
  other.base_ = nullptr;
  other.size_ = 0;
}

ExecRegion& ExecRegion::operator=(ExecRegion&& other) noexcept {
  if (this != &other) {
    this->~ExecRegion();
    base_ = other.base_;
    size_ = other.size_;
    other.base_ = nullptr;
    other.size_ = 0;
  }
  return *this;
}

ExecRegion::~ExecRegion() {
  if (base_ == nullptr) return;
#if defined(_WIN32)
  VirtualFree(base_, 0, MEM_RELEASE);
#else
  munmap(base_, size_);
#endif
  base_ = nullptr;
  size_ = 0;
}

// ---------------------------------------------------------------------------
// Assembler
// ---------------------------------------------------------------------------

Assembler::Assembler(ExecRegion& region) : region_(region) {}

void Assembler::check_reg64(Reg r) const {
  if (static_cast<uint8_t>(r) > 15)
    throw std::logic_error("microjit: invalid register");
}

void Assembler::check_reg8(Reg r) const { check_reg64(r); }

void Assembler::check_label(Label l) const {
  if (l.id == SIZE_MAX || l.id >= labels_.size())
    throw std::logic_error("microjit: invalid label");
}

void Assembler::ensure(size_t need) {
  if (size_ + need > region_.size())
    throw std::length_error(
        "microjit: exec region too small (" + std::to_string(size_ + need) +
        " bytes needed, " + std::to_string(region_.size()) + " available)");
}

void Assembler::grow(size_t need) { ensure(need); }

void Assembler::emit_u8(uint8_t v) {
  ensure(1);
  region_.data()[size_++] = v;
}

void Assembler::emit_u32(uint32_t v) {
  for (int i = 0; i < 4; ++i) emit_u8(static_cast<uint8_t>(v >> (8 * i)));
}

void Assembler::emit_bytes(const uint8_t* bytes, size_t len) {
  ensure(len);
  std::memcpy(region_.data() + size_, bytes, len);
  size_ += len;
}

void Assembler::emit_patch_site(Label l) {
  check_label(l);
  LabelState& state = labels_[l.id];
  if (state.bound) {
    // Backward reference: the target is known, patch immediately.
    int32_t rel = static_cast<int32_t>(state.offset - (size_ + 4));
    emit_u32(static_cast<uint32_t>(rel));
  } else {
    state.patch_sites.push_back(size_);
    emit_u32(0);  // forward reference: patched when the label is bound
  }
}

namespace {

// REX prefix; precedes the opcode byte. `force_reg`/`force_rm` request a REX
// even when no high bit or W bit is set (needed for byte register-direct
// operands where 4..7 means spl/bpl/sil/dil rather than ah/ch/dh/bh).
void rex(Assembler& a, bool w, uint8_t reg, uint8_t rm, bool force_reg,
         bool force_rm) {
  bool need = w || (reg & 8) || (rm & 8) || force_reg || force_rm;
  if (!need) return;
  a.emit_u8(0x40 | (w ? 0x8 : 0) | (((reg >> 3) & 1) << 2) | ((rm >> 3) & 1));
}

void modrm(Assembler& a, uint8_t mod, uint8_t reg, uint8_t rm) {
  a.emit_u8((mod << 6) | ((reg & 7) << 3) | (rm & 7));
}

// ModRM + SIB + displacement for a [base + disp] effective address. The REX
// prefix and the opcode byte must already have been emitted by the caller.
void emit_rm_body(Assembler& a, uint8_t reg, Reg base, int32_t disp) {
  const uint8_t base_code = static_cast<uint8_t>(base);
  const bool need_sib = (base_code & 7) == 4;
  const bool disp8 = disp >= -128 && disp <= 127;
  modrm(a, disp8 ? 1 : 2, reg, need_sib ? 4 : base_code);
  if (need_sib) a.emit_u8(0x20 | (base_code & 7));  // scale 0, index 4 (none)
  if (disp8) {
    a.emit_u8(static_cast<uint8_t>(disp));
  } else {
    a.emit_u32(static_cast<uint32_t>(disp));
  }
}

// Full [base + disp] form: REX, opcode, ModRM/SIB/disp. `force_reg` emits a
// REX for byte-register operands where 4..7 means spl/bpl/sil/dil rather than
// ah/ch/dh/bh; pass false when `reg` is an opcode group, not a register.
void emit_rm_op(Assembler& a, uint8_t opcode, uint8_t reg, Reg base,
                int32_t disp, bool force_reg, bool w) {
  rex(a, w, reg, static_cast<uint8_t>(base), force_reg, false);
  a.emit_u8(opcode);
  emit_rm_body(a, reg, base, disp);
}

// Register-only form: REX, opcode, ModRM (mod = 3).
void emit_reg_op(Assembler& a, uint8_t opcode, uint8_t reg, Reg rm,
                 bool force_reg, bool force_rm, bool w) {
  const uint8_t rm_code = static_cast<uint8_t>(rm);
  rex(a, w, reg, rm_code, force_reg, force_rm);
  a.emit_u8(opcode);
  modrm(a, 3, reg, rm_code);
}

// Group-1 op (81/83) with an immediate: REX.W, opcode, ModRM, imm8/imm32.
void emit_group1_imm(Assembler& a, uint8_t group, Reg rm, int32_t imm) {
  const bool imm8 = imm >= -128 && imm <= 127;
  rex(a, true, group, static_cast<uint8_t>(rm), false, false);
  a.emit_u8(imm8 ? 0x83 : 0x81);
  modrm(a, 3, group, static_cast<uint8_t>(rm));
  if (imm8) {
    a.emit_u8(static_cast<uint8_t>(imm));
  } else {
    a.emit_u32(static_cast<uint32_t>(imm));
  }
}

}  // namespace

// ---------------------------------------------------------------------------
// Data movement
// ---------------------------------------------------------------------------

void Assembler::mov_r64_imm(Reg dst, uint64_t imm) {
  check_reg64(dst);
  rex(*this, true, 0, static_cast<uint8_t>(dst), false, false);
  emit_u8(0xB8 + (static_cast<uint8_t>(dst) & 7));
  for (int i = 0; i < 8; ++i)
    emit_u8(static_cast<uint8_t>(imm >> (8 * i)));
}

void Assembler::mov_r64_imm32(Reg dst, int32_t imm) {
  check_reg64(dst);
  emit_reg_op(*this, 0xC7, 0, dst, false, false, true);
  emit_u32(static_cast<uint32_t>(imm));
}

void Assembler::mov_r64_r64(Reg dst, Reg src) {
  check_reg64(dst);
  check_reg64(src);
  emit_reg_op(*this, 0x89, static_cast<uint8_t>(src), dst, false, false, true);
}

void Assembler::mov_r64_m(Reg dst, Reg base, int32_t disp) {
  check_reg64(dst);
  check_reg64(base);
  emit_rm_op(*this, 0x8B, static_cast<uint8_t>(dst), base, disp, false, true);
}

void Assembler::mov_m_r64(Reg base, int32_t disp, Reg src) {
  check_reg64(base);
  check_reg64(src);
  emit_rm_op(*this, 0x89, static_cast<uint8_t>(src), base, disp, false, true);
}

void Assembler::lea_r64_m(Reg dst, Reg base, int32_t disp) {
  check_reg64(dst);
  check_reg64(base);
  emit_rm_op(*this, 0x8D, static_cast<uint8_t>(dst), base, disp, false, true);
}

void Assembler::mov_r8_m8(Reg dst, Reg base, int32_t disp) {
  check_reg8(dst);
  check_reg64(base);
  emit_rm_op(*this, 0x8A, static_cast<uint8_t>(dst), base, disp,
                static_cast<uint8_t>(dst) >= 4, false);
}

void Assembler::mov_m8_r8(Reg base, int32_t disp, Reg src) {
  check_reg64(base);
  check_reg8(src);
  emit_rm_op(*this, 0x88, static_cast<uint8_t>(src), base, disp,
                static_cast<uint8_t>(src) >= 4, false);
}

void Assembler::movzx_r32_m8(Reg dst, Reg base, int32_t disp) {
  check_reg64(dst);
  check_reg64(base);
  rex(*this, false, static_cast<uint8_t>(dst), static_cast<uint8_t>(base),
      false, false);
  emit_u8(0x0F);
  emit_u8(0xB6);
  emit_rm_body(*this, static_cast<uint8_t>(dst), base, disp);
}

void Assembler::movzx_r64_m8(Reg dst, Reg base, int32_t disp) {
  check_reg64(dst);
  check_reg64(base);
  rex(*this, true, static_cast<uint8_t>(dst), static_cast<uint8_t>(base),
      false, false);
  emit_u8(0x0F);
  emit_u8(0xB6);
  emit_rm_body(*this, static_cast<uint8_t>(dst), base, disp);
}

// ---------------------------------------------------------------------------
// Arithmetic and logic
// ---------------------------------------------------------------------------

void Assembler::add_r64_r64(Reg dst, Reg src) {
  check_reg64(dst);
  check_reg64(src);
  emit_reg_op(*this, 0x01, static_cast<uint8_t>(src), dst, false, false, true);
}

void Assembler::sub_r64_r64(Reg dst, Reg src) {
  check_reg64(dst);
  check_reg64(src);
  emit_reg_op(*this, 0x29, static_cast<uint8_t>(src), dst, false, false, true);
}

void Assembler::and_r64_r64(Reg dst, Reg src) {
  check_reg64(dst);
  check_reg64(src);
  emit_reg_op(*this, 0x21, static_cast<uint8_t>(src), dst, false, false, true);
}

void Assembler::or_r64_r64(Reg dst, Reg src) {
  check_reg64(dst);
  check_reg64(src);
  emit_reg_op(*this, 0x09, static_cast<uint8_t>(src), dst, false, false, true);
}

void Assembler::xor_r64_r64(Reg dst, Reg src) {
  check_reg64(dst);
  check_reg64(src);
  emit_reg_op(*this, 0x31, static_cast<uint8_t>(src), dst, false, false, true);
}

void Assembler::cmp_r64_r64(Reg lhs, Reg rhs) {
  check_reg64(lhs);
  check_reg64(rhs);
  emit_reg_op(*this, 0x39, static_cast<uint8_t>(rhs), lhs, false, false, true);
}

void Assembler::test_r64_r64(Reg a, Reg b) {
  check_reg64(a);
  check_reg64(b);
  emit_reg_op(*this, 0x85, static_cast<uint8_t>(b), a, false, false, true);
}

void Assembler::add_r64_imm(Reg dst, int32_t imm) {
  check_reg64(dst);
  emit_group1_imm(*this, 0, dst, imm);
}

void Assembler::sub_r64_imm(Reg dst, int32_t imm) {
  check_reg64(dst);
  emit_group1_imm(*this, 5, dst, imm);
}

void Assembler::and_r64_imm(Reg dst, int32_t imm) {
  check_reg64(dst);
  emit_group1_imm(*this, 4, dst, imm);
}

void Assembler::or_r64_imm(Reg dst, int32_t imm) {
  check_reg64(dst);
  emit_group1_imm(*this, 1, dst, imm);
}

void Assembler::xor_r64_imm(Reg dst, int32_t imm) {
  check_reg64(dst);
  emit_group1_imm(*this, 6, dst, imm);
}

void Assembler::cmp_r64_imm(Reg lhs, int32_t imm) {
  check_reg64(lhs);
  emit_group1_imm(*this, 7, lhs, imm);
}

void Assembler::add_r8_imm(Reg dst, int8_t imm) {
  check_reg8(dst);
  emit_reg_op(*this, 0x80, 0, dst, false, static_cast<uint8_t>(dst) >= 4, false);
  emit_u8(static_cast<uint8_t>(imm));
}

void Assembler::sub_r8_imm(Reg dst, int8_t imm) {
  check_reg8(dst);
  emit_reg_op(*this, 0x80, 5, dst, false, static_cast<uint8_t>(dst) >= 4, false);
  emit_u8(static_cast<uint8_t>(imm));
}

void Assembler::inc_r64(Reg r) {
  check_reg64(r);
  emit_reg_op(*this, 0xFF, 0, r, false, false, true);
}

void Assembler::dec_r64(Reg r) {
  check_reg64(r);
  emit_reg_op(*this, 0xFF, 1, r, false, false, true);
}

void Assembler::incb_m(Reg base, int32_t disp) {
  check_reg64(base);
  emit_rm_op(*this, 0xFE, 0, base, disp, false, false);
}

void Assembler::decb_m(Reg base, int32_t disp) {
  check_reg64(base);
  emit_rm_op(*this, 0xFE, 1, base, disp, false, false);
}

void Assembler::addb_m_imm(Reg base, int32_t disp, int8_t imm) {
  check_reg64(base);
  emit_rm_op(*this, 0x80, 0, base, disp, false, false);
  emit_u8(static_cast<uint8_t>(imm));
}

void Assembler::subb_m_imm(Reg base, int32_t disp, int8_t imm) {
  check_reg64(base);
  emit_rm_op(*this, 0x80, 5, base, disp, false, false);
  emit_u8(static_cast<uint8_t>(imm));
}

void Assembler::shl_r64_cl(Reg r) {
  check_reg64(r);
  emit_reg_op(*this, 0xD3, 4, r, false, false, true);
}

void Assembler::shr_r64_cl(Reg r) {
  check_reg64(r);
  emit_reg_op(*this, 0xD3, 5, r, false, false, true);
}

void Assembler::sar_r64_cl(Reg r) {
  check_reg64(r);
  emit_reg_op(*this, 0xD3, 7, r, false, false, true);
}

// ---------------------------------------------------------------------------
// Control flow
// ---------------------------------------------------------------------------

void Assembler::push_r64(Reg r) {
  check_reg64(r);
  const uint8_t code = static_cast<uint8_t>(r);
  if (code & 8) emit_u8(0x41);
  emit_u8(0x50 + (code & 7));
}

void Assembler::pop_r64(Reg r) {
  check_reg64(r);
  const uint8_t code = static_cast<uint8_t>(r);
  if (code & 8) emit_u8(0x41);
  emit_u8(0x58 + (code & 7));
}

void Assembler::call_r64(Reg r) {
  check_reg64(r);
  emit_reg_op(*this, 0xFF, 2, r, false, false, false);
}

void Assembler::call_imm32(int32_t rel) {
  emit_u8(0xE8);
  emit_u32(static_cast<uint32_t>(rel));
}

void Assembler::jmp_r64(Reg r) {
  check_reg64(r);
  emit_reg_op(*this, 0xFF, 4, r, false, false, false);
}

void Assembler::ret() { emit_u8(0xC3); }

void Assembler::syscall() {
  emit_u8(0x0F);
  emit_u8(0x05);
}

void Assembler::int3() { emit_u8(0xCC); }

void Assembler::nop(size_t count) {
  ensure(count);
  for (size_t i = 0; i < count; ++i) emit_u8(0x90);
}

Label Assembler::new_label() {
  Label l;
  l.id = labels_.size();
  labels_.emplace_back();
  return l;
}

void Assembler::bind(Label l) {
  check_label(l);
  LabelState& state = labels_[l.id];
  if (state.bound) throw std::logic_error("microjit: label bound twice");
  state.bound = true;
  state.offset = size_;
  for (size_t site : state.patch_sites) {
    // rel32 = target - end_of_instruction
    int32_t rel = static_cast<int32_t>(state.offset - (site + 4));
    for (int i = 0; i < 4; ++i)
      region_.data()[site + i] = static_cast<uint8_t>(rel >> (8 * i));
  }
  state.patch_sites.clear();
}

void Assembler::jmp(Label l) {
  check_label(l);
  emit_u8(0xE9);
  emit_patch_site(l);
}

void Assembler::jcc(Cc cc, Label l) {
  check_label(l);
  emit_u8(0x0F);
  emit_u8(0x80 | (static_cast<uint8_t>(cc) & 0xF));
  emit_patch_site(l);
}

void Assembler::finalize() {
  for (size_t i = 0; i < labels_.size(); ++i) {
    if (!labels_[i].bound)
      throw std::logic_error("microjit: unbound label " + std::to_string(i));
  }
}

}  // namespace microjit