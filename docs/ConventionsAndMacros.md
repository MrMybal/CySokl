# Conventions, macros and diagnostics

## Naming

- Namespace `cysokl`. Primitive aliases live in the inline namespace `cysokl::primitives`
  (`using namespace cysokl::primitives;` imports only them); literals in `cysokl::literals`.
- Macros: `CYSOKL_*` for configuration / identification (always defined to 0 or 1: use `#if`,
  never `#ifdef`), `CY_*` for tools meant to be used in client code.
- Types `PascalCase`, functions `camelCase`, constants `kPascalCase`, members `trailing_`.
  Container member functions also offer the STL spelling (`push_back`, `emplace_back`, `begin`...)
  so that standard algorithms and range-for work.

## Platform identification (`platform/Platform.h`)

| Macro | Meaning |
|---|---|
| `CYSOKL_OS_WINDOWS / LINUX / ANDROID / MACOS / IOS / FREEBSD / EMSCRIPTEN` | exactly one is 1 |
| `CYSOKL_OS_APPLE`, `CYSOKL_OS_POSIX`, `CYSOKL_OS_MOBILE` | groups |
| `CYSOKL_ARCH_X64 / X86 / ARM64 / ARM32 / WASM / RISCV64` | exactly one is 1 |
| `CYSOKL_ARCH_X86_FAMILY`, `CYSOKL_ARCH_ARM_FAMILY`, `CYSOKL_ARCH_64BIT` | groups |
| `CYSOKL_COMPILER_MSVC` | cl.exe only (not clang-cl) |
| `CYSOKL_COMPILER_CLANG`, `CYSOKL_COMPILER_CLANG_CL`, `CYSOKL_COMPILER_GCC` | |
| `CYSOKL_COMPILER_MSVC_ABI`, `CYSOKL_COMPILER_GNU_LIKE` | groups |
| `CYSOKL_DEBUG` | follows `NDEBUG` unless forced with `-DCYSOKL_DEBUG=0/1` |
| `CYSOKL_BUILD_DEBUG / DEVELOPMENT / SHIPPING` | build tier, exactly one is 1; Shipping is opt-in (`-DCYSOKL_BUILD_TIER=Shipping`), see [FoundationUtilities.md](FoundationUtilities.md) |
| `CYSOKL_BUILD_TIER_NAME` | `"Debug"`, `"Development"` or `"Shipping"` |
| `CYSOKL_HAS_EXCEPTIONS`, `CYSOKL_HAS_RTTI` | language features of the current TU |
| `CYSOKL_ASAN_ACTIVE`, `CYSOKL_TSAN_ACTIVE` | sanitizers of the current TU |
| `CYSOKL_SIMD_SSE2 / SSE42 / AVX2 / AVX512 / NEON / SVE` | what the compiler may emit **in this TU** (not what the CPU supports) |

## Compiler macros (`platform/Macros.h`)

| Macro | Purpose |
|---|---|
| `CY_FORCEINLINE`, `CY_NOINLINE`, `CY_COLD`, `CY_NORETURN` | inlining / code placement |
| `CY_RESTRICT`, `CY_VECTORCALL` | aliasing / calling convention (vectorcall on MSVC x86) |
| `CY_LIKELY(x)`, `CY_UNLIKELY(x)` | branch hints (expressions) |
| `CY_ASSUME(x)`, `CY_UNREACHABLE()` | optimiser facts — UB if false, never for validation |
| `CY_ASSUME_ALIGNED(p, n)`, `CY_PREFETCH(p)`, `CY_PREFETCH_WRITE(p)` | memory hints |
| `CY_DEBUGBREAK()` | breakpoint, usable as a `void` expression |
| `CY_OPTIMIZE_OFF` / `CY_OPTIMIZE_ON` | de-optimise a region to debug it in release |
| `CY_ALIGN(n)`, `CY_CACHELINE_SIZE` (64, overridable), `CY_SIMD_ALIGN` (64) | alignment |
| `CY_DLL_EXPORT`, `CY_DLL_IMPORT`, `CY_HIDDEN`, `CY_EXPORT`, `CY_EXTERN_C_EXPORT` | symbol visibility |
| `CY_NON_COPYABLE(T)`, `CY_NON_MOVABLE(T)`, `CY_NON_COPYABLE_NON_MOVABLE(T)`, `CY_DEFAULT_MOVABLE(T)` | class boilerplate |
| `CY_NO_UNIQUE_ADDRESS` | empty-member optimisation that also works on MSVC |
| `CY_PRINTF_FORMAT(f, a)`, `CY_NO_SANITIZE_ADDRESS` | attributes |
| `CY_WARNING_PUSH/POP`, `CY_WARNING_DISABLE_MSVC(id)`, `CY_WARNING_DISABLE_GNU("-Wx")` | local warning control |
| `CY_STRINGIFY`, `CY_CONCAT`, `CY_ANON_VAR(prefix)`, `CY_UNUSED`, `CY_ARRAY_COUNT` | utilities |

### Per-module API macro

CySokl is static by default and also supports a shared build. Every Cyngine module
that can be a DLL defines its own macro:

```cpp
#if defined(CYRENDER_SHARED)
#  if defined(CYRENDER_BUILDING)
#    define CYRENDER_API CY_DLL_EXPORT
#  else
#    define CYRENDER_API CY_DLL_IMPORT
#  endif
#else
#  define CYRENDER_API
#endif
```

## Bit flags

```cpp
enum class LoadFlags : u32 { None = 0, Async = 1u << 0, Cached = 1u << 1 };
CY_ENABLE_BITFLAGS(LoadFlags);          // in the enum's namespace
LoadFlags f = LoadFlags::Async | LoadFlags::Cached;
if (cysokl::hasAny(f, LoadFlags::Cached)) {}
```

Bit helpers (`BitFlags.h`, all `constexpr`): `popcount`, `countLeadingZeros`,
`countTrailingZeros`, `isPow2`, `nextPow2`, `log2Floor`, `log2Ceil`, `rotateLeft/Right`,
`lowBitsMask`, `alignUp`, `alignDown`, `isAligned`, `alignPtrUp/Down`, `isPtrAligned`.

## Errors: `Status` and `Result<T>` (`types/Status.h`)

- `Status` = `{ErrorCode, const char* message}` (16 bytes, trivially copyable, message must be a
  string literal / static storage). Compares by code only.
- `Result<T>` holds a `T` or a failed `Status`. Supports move-only and non-default-constructible
  types; `Result<void>` exists for generic code.
- `value()` is checked in **every** build (fatal `CY_PANIC` on error); `operator*` / `->` are
  checked in debug only; `valueOr(fallback)`.
- Propagation: `CY_TRY(expr)` and `CY_TRY_ASSIGN(decl_or_lvalue, expr)`.
- Module-specific codes: values `>= ErrorCode::UserBase` (0x8000).

## Assertions (`diag/Assert.h`)

| Macro | Builds | Evaluates expr | Default on failure | Value |
|---|---|---|---|---|
| `CY_ASSERT(e)` / `CY_ASSERT_MSG(e, fmt, ...)` | asserts enabled | only when enabled | break if debugger, else abort | `void` |
| `CY_VERIFY(e)` / `CY_VERIFY_MSG` | all | always | same as assert (when enabled) | `bool` |
| `CY_ENSURE(e)` / `CY_ENSURE_MSG` | all | always | report **once per call site**, continue | `bool` |
| `CY_PANIC(fmt, ...)` | all | — | always aborts after the handler | `[[noreturn]]` |

`CYSOKL_ENABLE_ASSERTS` defaults to `CYSOKL_DEBUG`. `CYSOKL_ENABLE_ENSURES` defaults to 1 except in
Shipping builds, where `CY_ENSURE` still evaluates its expression and yields its value but
reports nothing. Messages are printf-style (checked on GCC / Clang). The macros work with MSVC's traditional preprocessor (no `__VA_OPT__` requirement).

Handler injection (thread-safe, re-entrancy protected):

```cpp
cysokl::AssertAction myHandler(const cysokl::AssertInfo& info, void* user) {
    auto* log = static_cast<Logger*>(user);
    log->error("{} failed: {} ({}:{}) {}", kindName(info.kind), info.expression, info.file, info.line, info.message);
    return info.kind == cysokl::AssertKind::Ensure ? cysokl::AssertAction::Continue : cysokl::AssertAction::Abort;
}
cysokl::setAssertHandler(&myHandler, &logger);
```

## Scope guards

```cpp
FILE* f = std::fopen(path, "rb");
CY_DEFER { std::fclose(f); };                 // LIFO at scope exit
auto rollback = cysokl::makeScopeGuard([&] { undo(); });
commit();
rollback.dismiss();
```
