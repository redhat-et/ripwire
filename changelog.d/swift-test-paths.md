### Fixed — SwiftPM and Xcode test files are read as tests

A `Tests/` directory in any language, and for Swift and Objective-C a `<Name>Tests/` or `<Name>UITests/` folder or a `*Tests.swift` / `*Tests.m` / `*Tests.mm` file, now counts as test code, so `--test-gate`, `--affected`, `--exercises`, `--seams` and `--ignore-tests` stop treating XCTest methods as untested source. A singular `*Test.swift` name (`BloodTest`, `SpeedTest`) stays source, and so does a `*Tests` folder or file under SwiftPM's `Sources/` (or `Source/`) production root.
