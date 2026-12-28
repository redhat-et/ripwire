### Fixed — a Ruby call inside an RSpec example group no longer binds the one application method that shares its name

Inside `RSpec.describe … do`, `create( :user )` is FactoryBot's, `allow( x )` is rspec-mocks', and a nested `describe` is
RSpec's. A spec file's top level had no `self`, so such a receiver-less call fell to the name tier and bound whichever in-tree
method carried the name: an application service's `create`, a module's `def self.allow`, a service's `describe`. A group's
block now has a `self`, and Ruby's lookup for it answers the call. That lookup reaches the defs written in that file's
groups, a shared group's defs, top-level defs and a reopened `Object`. It also reaches the instance methods of the modules
the groups mix in (`config.include M` in `RSpec.configure`, `include M` in a group, `extend` and `prepend` in either, a
top-level `include M`, and the helper a helper spec describes): a module's, never a class's that shares its last segment
(`class Formula` beside `include Test::Helper::Formula`). It reaches those modules' ancestors too, each by the constant the
module's own include resolves to, so nothing `class Formula` includes comes along; and what a reopened `Object`, `Module` or
`Class` includes (`class Module; include T::Sig; end` answers `sig` in a group's body). An include counts under an `if` / `unless`
or a modifier too: the condition is not evaluated. Any other in-tree class's method, a def written inside another file's
group, and another language's function are out of reach. A call left with nothing is refused as `external=`.

A block that another object runs keeps the old reading, less the defs other files' groups hold: `instance_eval`,
`Class.new`, `::Class.new` and their kin, a `FactoryBot.define` written inside a group, and a block the tree is seen to hand
to another object. That is `<Const>.new( … ) do` or `described_class.new( … ) do` when the class or an ancestor has an
`initialize` taking `&block`, and `<Const>.build do` or a helper the group reaches (`formula do … end`) when its def passes
the block on to such a call. A method that only yields (`Array.new( 3 ) { … }`) leaves `self` alone.
`test/rubygroupselfcheck.sh`.

Measured with `--pin-census`, every call site, `main` (36028d41d) vs this change, 2026-12-27, on two Rails applications and
on the Homebrew tree that ships with every Homebrew install (`Library/Homebrew`, 7.0.22):

| | bound | external | unresolved | declined |
| --- | ---: | ---: | ---: | ---: |
| application A, before | 39,728 | 39,805 | 7,642 | 39,256 |
| application A, after | 38,896 | 60,187 | 3,712 | 23,636 |
| application B, before | 159,827 | 134,229 | 1,426 | 117,734 |
| application B, after | 130,893 | 202,422 | 1,426 | 78,475 |
| Homebrew, before | 97,831 | 58,009 | 508 | 30,739 |
| Homebrew, after | 77,951 | 78,795 | 483 | 29,858 |

On application B, 29,685 bound sites became `external=`, 25,772 of them `response`, `allow`, `before`, `get` and `describe`,
and so did 38,477 that `main` declined, 24,669 of them `create`. On application A, 870 bound sites did, 509 of which bound
`response` to a `spec/support` module that nothing includes, and 19,512 declined ones. On Homebrew 19,656 bound sites did,
`allow`, `let`, `context`, `raise_error`, `output` and `include` 19,310 of them. Sampled by hand: 20 of 20 losses right
on each of the three (the applications in the first round, Homebrew in the second, outside those six names and `sig`).

The gains are calls that now bind the helper Ruby runs: on B 783 newly bound and 753 retargeted, on A 38 and 18, on Homebrew
497 and 800, `formula` and `cask_path` from the configured helpers 1,035 of them and `Kernel`'s `with_env` and `which` 111. The first round (2026-12-24) checked B's
1,514 gains of that day against how the helper reaches the group: 1,453 are a `config.include`d module or a shared context the
calling file includes, 47 reach a shared context only through another context or shared examples, 13 lean on the unread `type:`
filter (below), and for 1 no include was found. ActiveRecord and ActiveSupport 8.1.4.1 `lib/` maps and censuses are
byte-identical.

Known floors, each pinned in the gate: a spec file's top level outside every group, and a `FactoryBot.define` block, keep
the old reading. `config.include M, type: :request` mixes M into every group, because the `type:` filter is not read. A
`let` is not an indexed definition, so a call to one is `external=` rather than an edge. A shared group's `def` is read as
reachable from every group, whether or not the calling file includes that group, and so is `include M` written in one
group's body. A module included by its bare name (`include Tools`) keeps the methods of every module of that name. A reopened
`Class`'s or `Module`'s method, one of a module either includes, and an extended module's, is kept anywhere in a group, though only the group's own body is a
class object. Three spellings that mix a module in are not read, and its methods are refused: `RSpec.configuration.include M`,
`[ A, B ].each { |m| config.include m }`, and an include in a reopened `Minitest::Spec`.
