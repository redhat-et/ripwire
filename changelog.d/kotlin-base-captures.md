### Changed — Kotlin base relations come from the tags query (#1122)

Kotlin class, object and named companion bases now use the shared `@reference.base` capture reader.
Delegated interfaces and qualified and generic bases keep their existing inheritance answers.
Function-type return types no longer create false base relations: `class K : Base(), (Int) -> Bar`
implements `Base`, not `Bar`, and `class F : () -> Unit` no longer extends `Unit`.
The parser version changes to invalidate cached extraction records. (thanks @HelloItsJustin, #1168)
