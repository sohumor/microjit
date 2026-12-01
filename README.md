# microjit

A tiny x86-64 machine-code assembler and executable-memory runtime for
runtime code generation, in dependency-free C++20. Emit native instructions
from C++, then call them — no external assembler, no codegen libraries.

```cpp
#include <microjit/x64.hpp>
using namespace microjit;

// int64_t add(int64_t a, int64_t b) { return a + b; }
// Arguments arrive in rcx/rdx on Windows, rdi/rsi on System V.
ExecRegion region(4096);
Assembler a(region);
#if defined(_WIN32)
a.mov_r64_r64(Reg::rax, Reg::rcx);
a.add_r64_r64(Reg::rax, Reg::rdx);
#else
a.mov_r64_r64(Reg::rax, Reg::rdi);
a.add_r64_r64(Reg::rax, Reg::rsi);
#endif
a.ret();

auto add = region.as_function<int64_t (*)(int64_t, int64_t)>();
std::printf("%d\n", add(2, 3));   // 5
```

And a full Brainfuck-to-native compiler in ~200 lines:

```
$ bfjit examples/hello.bf
Hello World!
```

## Features

- **Executable memory** — `ExecRegion` allocates read/write/execute pages
  (`VirtualAlloc` on Windows, `mmap` on POSIX) with RAII cleanup.
- **Assembler** — a focused subset of x86-64 with clean encodings:

  | group | instructions |
  | :--- | :--- |
  | moves | `mov` (reg/imm64/imm32/reg/mem, byte forms), `lea`, `movzx` |
  | arithmetic | `add` `sub` `and` `or` `xor` `cmp` `test` (reg/imm), byte ops, `inc` `dec`, `incb`/`decb`/`addb`/`subb` memory forms |
  | shifts | `shl` `shr` `sar` (by `cl`) |
  | control | `push` `pop` `call` (reg/rel32) `jmp` (reg/label) `jcc` (all 16 conditions) `ret` |
  | misc | `syscall` `int3` `nop` raw `emit_bytes` |

- **Labels** — forward and backward jumps via rel32 patches; `finalize()`
  verifies that every label is bound.
- **Correct encodings** — REX.W/R/X/B, SIB for `rsp`/`r12` addressing,
  disp8/disp32 selection, and the `spl`/`bpl`/`sil`/`dil` byte-register cases.
- **Errors** — region overflow (`std::length_error`) and misuse
  (`std::logic_error` for unbound labels, invalid registers, double binds).

## Example: Brainfuck JIT

`examples/bfjit.cpp` compiles Brainfuck straight to native code:

- tape pointer in `r15`, tape base in `r12`
- `+`/`-` become `inc`/`dec byte [r15]`
- `[`/`]` become `test` + forward `jz` / backward `jmp`
- `.`/`,` call the `put`/`get` callbacks from `BfCtx`
- callee-saved registers are pushed/popped around the body

```bash
cmake -S . -B build
cmake --build build
./build/bfjit examples/hello.bf   # Hello World!
echo "+[,.]" | ./build/bfjit      # echo stdin to stdout
```

## Building

Requires CMake >= 3.20 and a C++20 compiler. No dependencies.

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build
```

On Windows with a standalone LLVM install,
`cmake/toolchains/llvm-windows.cmake` provides a clang-cl + lld toolchain
(needs the Windows SDK).

## Tests

- **Golden encodings** — exact byte sequences for every emitted instruction
  form, including REX/SIB/disp8 edge cases and label patching.
- **Execution** — generated code is actually run: arithmetic, loops with
  forward/backward branches, memory round-trips, calling back into C, and a
  callee-saved-register preservation check that runs entirely in generated
  code (portable across Windows and SysV ABIs).
- **Brainfuck** — Hello World, cell wrap-around, pointer moves, nested loops,
  loop skipping, I/O, EOF handling, unbalanced-bracket errors.

## Platform support

Executing generated code requires an x86-64 CPU. The assembler itself is
architecture-neutral (it just encodes bytes), but `ExecRegion` only runs on:

| platform | executable memory |
| :--- | :--- |
| Windows x64 | `VirtualAlloc(PAGE_EXECUTE_READWRITE)` |
| Linux x64 | `mmap(PROT_READ\|PROT_WRITE\|PROT_EXEC)` |
| macOS x64 | `mmap(PROT_READ\|PROT_WRITE\|PROT_EXEC)` |

On other architectures (e.g. Apple Silicon) the encoding tests still run, but
the execution tests are compiled out.

Calling-convention note: the library itself is ABI-neutral — it emits exactly
the bytes you ask for. The Brainfuck example uses `#ifdef _WIN32` only to pick
the right argument registers for its `BfCtx*` parameter.

## Why

Writing machine code by hand is the fastest way to learn how x86-64 actually
works — and a JIT is one of the most satisfying things to build in C++. This
project keeps the scope small on purpose: enough instructions to compile a
real language (Brainfuck), and nothing more.

## License

MIT — see [LICENSE](LICENSE).