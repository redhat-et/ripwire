### Fixed — a Ruby call inside an RSpec example group no longer binds the one application method that shares its name

Inside `RSpec.describe … do`, `create( :user )` is FactoryBot's, `allow( x )` is rspec-mocks', and a nested `describe` is
RSpec's. A spec file's top level had no `self`, so such a receiver-less call fell to the name tier and bound whichever in-tree
method carried the name: an application service's `create`, a module's `def self.allow`, a service's `describe`. A group's
block now has a `self`, and Ruby's lookup for it answers the call. That lookup reaches the defs written in that file's
groups, a shared group's defs, top-level defs and a reopened `Object`. It also reaches the modules the groups mix in
(`config.include M` in `RSpec.configure`, `include M` in a group, a top-level `include M`, and the helper a helper spec
describes) and their ancestors. An include counts under an `if` / `unless` or a modifier too: the condition is not
evaluated. Any other in-tree class's method, a def written inside another file's group, and another language's function are
out of reach. A call left with nothing is refused as `external=`. A block that hands `self` elsewhere (`instance_eval`,
`Class.new`, `::Class.new` and their kin, and a `FactoryBot.define` written inside a group) keeps the old reading.
`test/rubygroupselfcheck.sh`.

Measured with `--pin-census` on two Rails applications, every call site, `main` (b9ee0580) vs this change, 2026-12-24:

| | bound | external | unresolved | declined |
| --- | ---: | ---: | ---: | ---: |
| application A, before | 39,728 | 39,805 | 7,642 | 39,256 |
| application A, after | 38,889 | 60,194 | 3,712 | 23,636 |
| application B, before | 156,797 | 132,674 | 1,388 | 115,978 |
| application B, after | 128,151 | 200,171 | 1,388 | 77,127 |

On application B, 29,411 bound sites became `external=`. 25,506 of them are `response`, `allow`, `before`, `get` and
`describe`, and each was read through its target: an application service's or module's method of the name, or a `def`
written inside another spec file's group. A further 38,086 sites that `main` declined are `external=` too, 24,423 of them
`create`. On application A, 876 bound sites became `external=`, 509 of which bound `response` to a `spec/support` module
that nothing includes, and 19,513 declined ones did. Sampled by hand: 20 of 20 losses right on each application.

The gains are calls that now bind the helper Ruby runs: on B 765 newly bound and 749 retargeted from another spec file's
`def`, on A 37. All 1,514 on B were checked against how the helper reaches the group: 1,453 are a `config.include`d
module or a shared context the calling file includes, 47 reach a shared context only through another context or shared
examples, 13 lean on the unread `type:` filter (below), and for 1 no include was found. All 37 on A bind a module
`RSpec.configure` includes. ActiveRecord and ActiveSupport 7.2.3.2 `lib/` maps and censuses are byte-identical.

Known floors, each pinned in the gate: a spec file's top level outside every group, and a `FactoryBot.define` block, keep
the old reading. `config.include M, type: :request` mixes M into every group, because the `type:` filter is not read. A
`let` is not an indexed definition, so a call to one is `external=` rather than an edge. A shared group's `def` is read as
reachable from every group, whether or not the calling file includes that group, and so is `include M` written in one
group's body. A module is known by its final segment, as every Ruby owner in the index is, so a group that includes
`Admin::Helpers` keeps `Other::Helpers`' methods too. A reopened `Class`'s or `Module`'s method is kept anywhere in a group,
though only the group's own body is a class object.
