### Fixed — a C/C++ class declared with an export macro (`class LIB_API Name { … };`) is indexed as `Name`, with its members

Libraries mark exported types with a macro between the class key and the name (`class Q_CORE_EXPORT QObject`,
`struct FOO_EXPORT Bar`, `class LLVM_LIBRARY_VISIBILITY X`). Without the macro's definition tree-sitter-cpp (and
tree-sitter-c for `struct`) read the macro as the class name and the rest as a function definition: the class had no
row, a nested one was named after the macro, and every member declared inside came out as a free `fn` scoped to the
namespace. Every C-family file now has those head macros (an ALL-CAPS identifier, or several, before the real name,
the head ending at `{` or a base clause, the body declaring members) blanked to spaces for a re-parse that keeps every
offset; the second parse is kept unless it holds more error bytes. Forward declarations, `struct stat st;`,
brace-initialised variables and functions returning an elaborated type are not touched. `--uses=MACRO` lists each head
site as a `type` use. Gate: `test/exportmacrocheck.sh`. Parser version 388 (extraction identity; cache format unchanged).
