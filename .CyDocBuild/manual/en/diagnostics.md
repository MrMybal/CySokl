---
id: diagnostics
title: Errors, assertions and callbacks
description: Return recoverable errors and report contract violations.
section: Reference
parent: overview
order: 70
revision: 1
---

## Return errors as values {#result}

```cpp
cysokl::Result<cysokl::Uuid> assetId(std::string_view path) {
    if (path.empty()) {
        return cysokl::Status(cysokl::ErrorCode::InvalidArgument, "empty path");
    }
    return cysokl::Uuid::generateV5(cysokl::Uuid::kNamespaceUrl, path);
}
```

`Status` holds an `ErrorCode` and an optional message with static storage duration.
It does not own the text: use a literal, never a temporary string's `c_str()`.
`Result<T>` contains a value or a failed status; it supports move-only types and
`Result<void>`. Inspect `ok()` before access. `value()` on failure triggers
`CY_PANIC` in every build; `operator*` and `operator->` check only in debug builds.

`CY_TRY(expr)` propagates a failure; `CY_TRY_ASSIGN(declaration_or_lvalue, expr)`
extracts a value or returns its status. Use them inside a function whose return type
accepts `Status`. Module-specific error codes start at `ErrorCode::UserBase`.

## Select a diagnostic {#assertions}

| Macro | Evaluation and failure |
| --- | --- |
| `CY_ASSERT` / `CY_ASSERT_MSG` | Expression evaluated only when assertions are enabled |
| `CY_VERIFY` / `CY_VERIFY_MSG` | Always evaluates; assertion handling when enabled; returns bool |
| `CY_ENSURE` / `CY_ENSURE_MSG` | Always evaluates; reports once per call site when enabled; continues |
| `CY_PANIC` | Always fatal, even if a custom handler returns Continue |

Assertion enablement defaults to `CYSOKL_DEBUG`; ensure reporting is disabled by
default in Shipping. Messages use printf formatting. Put required side effects in
ordinary code or a macro that always evaluates its expression.

`setAssertHandler(handler, user)` installs a thread-safe handler/user pair. The
handler receives `AssertInfo` on the failing thread and can be called concurrently.
It returns `AssertAction::Continue`, `Break` or `Abort` as appropriate; panic still
aborts after the callback returns. Produce any crash record inside the callback.
Avoid raising another assertion there and remove handlers owned by an unloading DLL.

## Allocation-free callbacks {#callbacks}

`FunctionRef<Signature>` is a non-owning view, suitable for synchronous callback
parameters. Its callable must outlive every invocation. Do not store a reference to
a temporary lambda for later use.

`SmallFunction<Signature, InlineBytes>` owns a move-only inline callable and never
allocates. Captures larger than the chosen capacity fail at compile time. Increase
the capacity or reduce the capture. Both callback types must be nonempty before use.
