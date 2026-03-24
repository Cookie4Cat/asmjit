// This file is part of AsmJit project <https://asmjit.com>
//
// See asmjit.h or LICENSE.md for license and copyright information
// SPDX-License-Identifier: Zlib

#include <asmjit/core.h>
#if ASMJIT_ARCH_ARM >= ASMJIT_ARCH_ARM64 && !defined(ASMJIT_NO_AARCH64) && !defined(ASMJIT_NO_JIT)

#include <asmjit/a64.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

using namespace asmjit;

static void fail(const char* message, Error err) {
  printf("** FAILURE: %s (%s) **\n", message, DebugUtils::errorAsString(err));
  exit(1);
}

int main() {
  printf("AsmJit AArch64 Veneer Test\n\n");

  Environment env = Environment::host();
  JitAllocator allocator;

#ifndef ASMJIT_NO_LOGGING
  FileLogger logger(stdout);
  logger.setIndentation(FormatIndentationGroup::kCode, 2);
#endif

  CodeHolder code;
  code.init(env);

#ifndef ASMJIT_NO_LOGGING
  code.setLogger(&logger);
#endif

  printf("Generating code:\n");
  a64::Assembler a(&code);

  FuncDetail func;
  func.init(FuncSignature::build<int>(), code.environment());

  FuncFrame frame;
  frame.init(func);
  frame.finalize();

  a.emitProlog(frame);

  uint64_t farAddress = 0x0000100000000000ULL;
  a.bl(Imm(farAddress));

  a.mov(a64::w0, 42);
  a.emitEpilog(frame);

  printf("\nFlattening code:\n");
  Error err = code.flatten();
  if (err)
    fail("Failed to flatten code", err);

  printf("Sections (before relocation):\n");
  for (Section* section : code.sectionsByOrder()) {
    printf("  [0x%08X %s] {Id=%u Size=%u}\n",
           uint32_t(section->offset()),
           section->name(),
           section->id(),
           uint32_t(section->realSize()));
  }

  size_t codeSize = code.codeSize();
  printf("  Final code size: %zu\n", codeSize);

  if (code.hasUnresolvedLinks()) {
    printf("\nResolving cross-section links:\n");
    printf("  Before: %zu\n", code.unresolvedLinkCount());

    err = code.resolveUnresolvedLinks();
    if (err)
      fail("Failed to resolve cross-section links", err);

    printf("  After: %zu\n", code.unresolvedLinkCount());
  }

  if (code.hasAddressTable()) {
    Section* addrtab = code.addressTableSection();
    printf("\nAddress table section created:\n");
    printf("  Offset: 0x%08X\n", uint32_t(addrtab->offset()));
    printf("  Size: %u\n", uint32_t(addrtab->realSize()));
  }

  JitAllocator::Span span;
  err = allocator.alloc(span, codeSize);
  if (err)
    fail("Failed to allocate executable memory", err);

  uint64_t baseAddress = 0x0000000000100000ULL;

  printf("\nRelocating to base address: 0x%llX\n", (unsigned long long)baseAddress);
  printf("  Target branch address: 0x%llX\n", (unsigned long long)farAddress);
  printf("  Distance: 0x%llX bytes (%.1f MB)\n",
         (unsigned long long)(farAddress - baseAddress),
         (farAddress - baseAddress) / (1024.0 * 1024.0));

  err = code.relocateToBase(baseAddress);
  if (err)
    fail("Failed to relocate code", err);

  printf("\nSections (after relocation):\n");
  for (Section* section : code.sectionsByOrder()) {
    printf("  [0x%08X %s] {Id=%u Size=%u}\n",
           uint32_t(section->offset()),
           section->name(),
           section->id(),
           uint32_t(section->realSize()));
  }

  bool veneerSectionFound = false;
  for (Section* section : code.sectionsByOrder()) {
    if (strcmp(section->name(), ".veneer") == 0) {
      veneerSectionFound = true;
      printf("\n** Veneer section successfully created! **\n");
      printf("  Offset: 0x%08X\n", uint32_t(section->offset()));
      printf("  Size: %u bytes\n", uint32_t(section->realSize()));
      break;
    }
  }

  if (!veneerSectionFound) {
    fail("Veneer section was NOT created (test did not exercise veneer path)", kErrorOk);
  }

  allocator.write(span, [&](JitAllocator::Span& span) noexcept -> Error {
    return code.copyFlattenedData(span.rw(), codeSize, CopySectionFlags::kPadTargetBuffer);
  });

  printf("\n** SUCCESS **\n");
  printf("The veneer mechanism was properly set up.\n");
  printf("(Note: Function not executed as it would branch to an invalid address)\n");

  allocator.release(span.rx());
  return 0;
}

#else
int main() {
  printf("!! This test is disabled: ASMJIT_NO_JIT or unsuitable target architecture !!\n\n");
  return 0;
}
#endif // ASMJIT_ARCH_ARM >= ASMJIT_ARCH_ARM64 && !ASMJIT_NO_AARCH64 && !ASMJIT_NO_JIT
