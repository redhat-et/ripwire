#pragma once
// looplang_rs.h — the super-linear kind's Rust (§6.4): lane L-RS fills the rows; lex Brace (lifetime, raw string, nested comment), decl NameColonType, lambda Pipe.
// A stub: no rows, status Off, so the language prints nothing and its files are not read. A lane fills only this file (and
// its fenced region in loopfacts.h), then sets status by its PREREG bar.

#include "loopfacts.h"

namespace rw::loopfacts::rs
{

inline constexpr LoopLang kRust{
    .lang = Lang::Rust, .alsoLang = Lang::Rust, .status = Status::Off, .lex = LexMode::Brace,
    .lexFacts = { .lineComment = "//", .nestedBlockComments = true, .rawStrings = true, .lifetimes = true }, .blocks = Blocks::Brace,
    .lambda = LambdaForm::Pipe, .paths = { .selfWord = "self" }, .decl = DeclForm::NameColonType, .revision = 0,
};

}   // namespace rw::loopfacts::rs
