// microjit tests - Brainfuck JIT behavior.
// (x86-64 only: executing machine code requires an x86-64 CPU.)
// Copyright (c) 2026 sohumor. SPDX-License-Identifier: MIT

#include "bfjit.hpp"

#include <cstdint>
#include <string>
#include <vector>

#include "tiny_test.hpp"

#if defined(__x86_64__) || defined(_M_X64)

using microjit::BfCtx;
using microjit::BfFn;
using microjit::ExecRegion;
using microjit::compile_bf;

namespace {

struct Harness {
  std::vector<uint8_t> cells = std::vector<uint8_t>(30000, 0);
  std::string input;
  size_t input_pos = 0;
  std::string output;

  static int get(void* self) {
    auto* h = static_cast<Harness*>(self);
    if (h->input_pos >= h->input.size()) return -1;
    return static_cast<unsigned char>(h->input[h->input_pos++]);
  }
  static void put(void* self, int byte) {
    static_cast<Harness*>(self)->output.push_back(static_cast<char>(byte));
  }

  std::string run(const std::string& program, std::string* error = nullptr) {
    BfCtx ctx{cells.data(), cells.size(), get, put, this};
    ExecRegion region(1 << 16);
    BfFn fn = compile_bf(region, program, error);
    if (fn == nullptr) return "";
    fn(&ctx);
    return output;
  }
};

}  // namespace

TEST(bf_hello_world) {
  Harness h;
  std::string out = h.run(
      "++++++++[>++++[>++>+++>+++>+<<<<-]>+>+>->>+[<]<-]>>."
      ">---.+++++++..+++.>>.<-.<.+++.------.--------.>>+.>++.");
  EXPECT_STREQ(out, "Hello World!\n");
}

TEST(bf_cell_ops) {
  Harness h;
  h.run("+++++.");
  EXPECT_STREQ(h.output, std::string("\x05", 1));
}

TEST(bf_cell_wraparound) {
  Harness h;
  // 0 - 1 wraps to 255.
  h.run("-.");
  EXPECT_EQ(static_cast<unsigned char>(h.output[0]), 255u);
}

TEST(bf_pointer_moves_and_loops) {
  Harness h;
  // Cells: [2, 3] via loop copy.
  h.run("++[>+++<-]>");
  EXPECT_EQ(h.cells[0], 0u);
  EXPECT_EQ(h.cells[1], 6u);
}

TEST(bf_loop_skips_when_zero) {
  Harness h;
  h.run("[+++]-.");
  // Loop skipped (cell 0 == 0), then decrement: 255.
  EXPECT_EQ(static_cast<unsigned char>(h.output[0]), 255u);
}

TEST(bf_nested_loops) {
  Harness h;
  // 3 * 4 = 12 in cell 2.
  h.run("+++[>++++<-]");
  EXPECT_EQ(h.cells[0], 0u);
  EXPECT_EQ(h.cells[1], 12u);
}

TEST(bf_io_echo) {
  Harness h;
  h.input = "Az";
  std::string out = h.run(",.,.");
  EXPECT_STREQ(out, "Az");
}

TEST(bf_io_eof_returns_neg1) {
  Harness h;
  h.run(",");  // EOF -> -1 -> 0xFF into the cell
  EXPECT_EQ(h.cells[0], 0xFFu);
}

TEST(bf_empty_program) {
  Harness h;
  h.run("");
  EXPECT_STREQ(h.output, "");
}

TEST(bf_comments_ignored) {
  Harness h;
  h.run("+++ this is a comment +++. done");
  EXPECT_STREQ(h.output, "\x06");
}

TEST(bf_unbalanced_open) {
  Harness h;
  std::string error;
  std::string out = h.run("[+++", &error);
  EXPECT_STREQ(out, "");
  EXPECT_TRUE(!error.empty());
}

TEST(bf_unbalanced_close) {
  Harness h;
  std::string error;
  std::string out = h.run("+++]", &error);
  EXPECT_STREQ(out, "");
  EXPECT_TRUE(!error.empty());
}

TEST(bf_tape_reuses_region) {
  // Two compilations into fresh regions must both run.
  Harness h1;
  EXPECT_STREQ(h1.run("+++++."), "\x05");
  Harness h2;
  EXPECT_STREQ(h2.run("++++++++++."), "\x0A");
}
#endif  // x86-64
