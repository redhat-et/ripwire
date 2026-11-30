#pragma once
// looplang_py.h — the super-linear kind's Python (GENERIC-LOOP-FACTS §6.2): lane L-PY fills the rows; lex Python, blocks Indent, decl AssignOnly, lambda PyLambda, comp Bracketed.
// A stub: no rows, status Off, so the language prints nothing and its files are not read. A lane fills only this file (and
// its fenced region in loopfacts.h), then sets status by its PREREG bar.

#include "loopfacts.h"

namespace rw::loopfacts::py
{

inline constexpr LoopLang kPython{
    .lang = Lang::Python, .alsoLang = Lang::Python, .status = Status::Off, .lex = LexMode::Python, .lexFacts = { .lineComment = "#" }, .blocks = Blocks::Indent,
    .lambda = LambdaForm::PyLambda, .comp = CompForm::Bracketed, .paths = { .selfWord = "self" }, .decl = DeclForm::AssignOnly, .revision = 0,
};

}   // namespace rw::loopfacts::py
