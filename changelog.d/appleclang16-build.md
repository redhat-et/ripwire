### Fixed — source builds on AppleClang 16 (`std::formatter<InternedTextOf>` and `leafName`)

Two C++23 standard-library assumptions that compiled on Xcode 26.6 / GCC / Clang 18 failed on AppleClang 16 (macOS Command Line Tools):

- `std::formatter<rw::InternedTextOf<Domain>, char>::format` (`src/infra/internedtext.h`) now templates on `FormatContext` instead of pinning `std::format_context&`, so libc++'s `std::formattable` concept check succeeds for `std::format` and `std::format_to` calls (such as `src/fordottedstring.h`).
- `filesyms_detail::leafName` (`src/forfilesyms.h`) uses `std::string_view::find_last_of( ".:#" )` with an explicit `npos` guard instead of `std::ranges::find_last_if`, which AppleClang 16's libc++ does not ship.
