### Fixed — Python: a method call on a call's result binds through the return annotation; `@overload` stubs are no call targets

- Python: a method call on a call's result now binds through the callee's return annotation. `make().step()` and
  `eng = make(); eng.step()` reach `Engine.step` when `make` is annotated `-> Engine` (also a string forward
  reference, `Optional[...]` / `X | None`, an inherited method, `await` on an `async def`, and `-> Self` on a class
  with no subclass in the tree). Union, TypeVar, Protocol, a reassigned local and an un-awaited coroutine still
  decline. vllm + vllm-omni: about 1.5 k declined calls gain a proven edge and about 1.05 k split calls bind one
  target.
- Python: `@overload` / `@typing.overload` stubs are no longer call targets when the same file and scope also hold the
  implementation; the call binds the implementation alone. A stub group with no implementation beside it (a stub-only
  module, an `if TYPE_CHECKING:` block, an implementation in another file) keeps today's answer. `--callers` still
  lists every definition, stubs included.
