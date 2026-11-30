#pragma once
// looplang_ts.h — the super-linear kind's TypeScript and JavaScript (§6.3): lane L-TS fills the rows; lex Brace (regex, template), decl NameColonType, lambda Arrow.
// A stub: no rows, status Off, so the language prints nothing and its files are not read. A lane fills only this file (and
// its fenced region in loopfacts.h), then sets status by its PREREG bar.

#include "loopfacts.h"

namespace rw::loopfacts::ts
{

inline constexpr LoopLang kTypeScript{
    .lang = Lang::TypeScript, .alsoLang = Lang::JavaScript, .status = Status::Off, .lex = LexMode::Brace,
    .lexFacts = { .lineComment = "//", .backtickTemplate = true, .regexLiterals = true }, .blocks = Blocks::Brace, .lambda = LambdaForm::Arrow,
    .paths = { .selfWord = "this" }, .decl = DeclForm::NameColonType, .revision = 0,
};

}   // namespace rw::loopfacts::ts
