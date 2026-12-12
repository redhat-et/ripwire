### Documented — CONTRIBUTING says how to build and test on Windows (#937, #970, thanks @rdxrahul12)

A new "Building on Windows" section covers the native build with the free Visual Studio Build Tools
(`cl` or `clang-cl`, both built by CI), running the `bash` gates from Git Bash, and WSL2 with Red Hat's
official RHEL image as the slower second choice for a gate that won't run natively. It states plainly that MinGW-w64 GCC does not build yet
and links the help-wanted issue for it (#970), prompted by @rdxrahul12's report in #937.
