#!/usr/bin/env bash
# rubygroupselfcheck.sh — gate for the self of an RSpec example group: a receiver-less call inside `RSpec.describe … do`
# is sent to the example (or, at the group's own body, the group class), and Ruby answers it from THAT object's lookup.
# Before this round a spec file's top level had no self at all (graph.h RubyTopSelf leaves a `.rb` file's top level
# alone), so the call fell to the name tier and bound whichever in-tree method shared its name: FactoryBot's `create`
# an application service's `create`, rspec-mocks' `allow` a module's `def self.allow`, a nested `describe` a service's
# `describe` — 12,460 sites on one Rails application (docs/research/ruby-roadmap.md §2.1).
# THE RULE (ingest_ruby.h captureRubyExampleGroups; graph.h RubyTopSelf; the parser version is kParserVer's note):
#   * inside an example group's block — describe/context/feature/example_group and their x-/f- spellings, the shared
#     groups, and an `RSpec.configure` block, whose hooks run on examples — self is the group's: a receiver-less call
#     reaches a def written in test code with no class around it (a group's own method, a spec/support top-level def), a
#     reopened Object, Kernel or BasicObject, a method of a module the groups mix in (`config.include M`, `include M`
#     written in a group, `extend` and `prepend` too, and the helper a helper spec describes — rspec-rails mixes it in) and of
#     that module's ancestors (the constants its own includes resolve to) — a module's instance method, never a class's or a
#     module's own `def self.m` — or of a module a reopened Object, Kernel, BasicObject, Module or Class includes,
#     and any candidate whose owner the tree does not define;
#   * any other in-tree class's or module's method is no method of the example, and neither is a def written inside
#     ANOTHER file's group (that group's own) nor another language's definition: it leaves the call's set, and a call left with none is refused as external —
#     the method Ruby runs is RSpec's, FactoryBot's, Capybara's, a `let`'s, outside the index;
#   * a block that hands self to another object (`instance_eval`, `instance_exec`, `class_eval`, `class_exec`,
#     `module_eval`, `module_exec`, `Class.new`, `Module.new`, `Struct.new`, `Data.define` — `::Class.new` too — and a
#     `FactoryBot.define` / `FactoryGirl.define` written inside a group) is left as before, and so is a class or module
#     written inside a group (its own self is RubySelfReach's); so is a block an in-tree
#     object runs on itself: `<Const>.new( … ) do` and `described_class.new( … ) do` when the class or an ancestor defines
#     an `initialize` taking `&block`, and a helper the group reaches, or a class method (`<Const>.build do`), that hands its
#     `&block` to one of these spellings or on to another such helper (`formula do … end` → `Class.new( ::Formula, &block )`).
#     In every one of these blocks a def written inside ANOTHER file's group stays out: no object answers it;
#   * an include counts wherever the program states it: under an `if` / `unless` or a modifier (`config.include M if …`),
#     and at a file's top level (`include M` there mixes M into Object, so every example answers it).
#
# Stated floors, each pinned below:
#   (a) a spec file's top level OUTSIDE every group is left as before (its self is main; the name tier binds).
#   (b) a `FactoryBot.define` block is another self (FactoryBot's definition proxy answers every name); left as before.
#   (c) `config.include M, type: :request` mixes M into every group, not only request specs: the type filter is not read.
#   (d) `include M` written in ONE group's body counts for every group, in every file: the including group is not kept.
#   (e) a method of a reopened Class or Module, or of a module one includes, is kept anywhere in a group, though only the group's own body is a class
#       object (inside `it` self is an example, which answers neither).
#   (f) a module is known as far as the include writes its path: `include Admin::Helpers` keeps Admin::Helpers (and an
#       Outer::Admin::Helpers) and not Other::Helpers, but a bare `include Tools` keeps Shed::Tools' methods too, and
#       `include Suite::Helper::Crate` keeps a top-level Crate's: either path may be the other's tail.
#   (g) `[ A, B ].each { |m| config.include m }` names no constant at the include: A's and B's methods are refused.
#   (h) `RSpec.configuration.include M`, written outside a configure block, is not read: M's methods are refused.
#   (i) an include in a reopened Minitest::Spec is that class's, not a group's: its methods are refused in `describe … do`.
#
# Usage:  test/rubygroupselfcheck.sh   |   RIPWIRE_BIN=asan/ripwire test/rubygroupselfcheck.sh
# Exits non-zero on any failure. Self-contained via mktemp.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ echo "  PASS  $1" || { fail=1; echo "  FAIL  could not write the PASS line for: $1"; }; return 0; }
no(){ echo "  FAIL  $1"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" rubygroupselfcheck   # a binary that cannot run fails every arm: stop before them

DIR="$( mktemp -d )" || { echo "cannot create a temporary directory — the fixture has nowhere to go"; exit 2; }
trap 'rm -rf "$DIR"' EXIT
FIX="$DIR/fix"
for d in app/models app/services app/helpers app/javascript config/initializers lib spec/support spec/requests spec/models spec/factories spec/helpers spec/views
do
    mkdir -p "$FIX/$d"
done

# An application's methods that share a name with FactoryBot's and RSpec's DSL: the ONE in-tree definition of each name.
cat > "$FIX/app/services/abacus.rb" <<'RUBY'
class Abacus
  def create
    true
  end

  def build
    true
  end

  def describe
    "abacus"
  end
end
RUBY

# the application's JavaScript shares FactoryBot's names too: no Ruby lookup reaches a JavaScript function, so the call is
# refused as external — never `unresolved=` because the only namesake left after the cut was another language's
cat > "$FIX/app/javascript/widgets.js" <<'JS'
export function create( attrs ) { return attrs; }
export function describe( w ) { return String( w ); }
JS

cat > "$FIX/config/initializers/audit_gate.rb" <<'RUBY'
module AuditGate
  def self.allow( reason: )
    yield
  end
end
RUBY

cat > "$FIX/app/models/widget.rb" <<'RUBY'
class Widget
  def spin
    true
  end

  def spin_count
    1
  end
end
RUBY

cat > "$FIX/lib/site.rb" <<'RUBY'
class Object
  def site_name
    "site"
  end
end
RUBY

cat > "$FIX/spec/rails_helper.rb" <<'RUBY'
RSpec.configure do |config|
  config.include FactoryBot::Syntax::Methods
  config.include NetHelper, type: :request
  config.include FlagHelper if ENV[ "FLAGS" ]
  config.include Test::Helper::Formula
  config.extend TableHelper
  config.prepend FrontHelper
  [ LoopHelper ].each { |m| config.include m }
  config.before do
    reset_clock # @configure_hook
  end
end
RUBY

cat > "$FIX/spec/support/net_helper.rb" <<'RUBY'
module NetHelper
  include JsonHelper

  def wire_response
    {}
  end
end
RUBY

cat > "$FIX/spec/support/json_helper.rb" <<'RUBY'
module JsonHelper
  def parsed_body
    {}
  end
end
RUBY

cat > "$FIX/spec/support/money_helper.rb" <<'RUBY'
module MoneyHelper
  def cents
    100
  end
end
RUBY

cat > "$FIX/spec/support/clock.rb" <<'RUBY'
def reset_clock
  true
end
RUBY

cat > "$FIX/spec/support/spinning.rb" <<'RUBY'
RSpec.shared_examples "a spinner" do
  it "spins" do
    charge # @shared
  end
end
RUBY

# rspec-rails mixes the helper module a helper spec describes into its groups: by location (spec/helpers/, under
# infer_spec_type_from_file_location!) or by `type: :helper`
cat > "$FIX/app/helpers/badge_helper.rb" <<'RUBY'
module BadgeHelper
  def badge_for( user )
    user.to_s
  end
end
RUBY

cat > "$FIX/app/helpers/title_helper.rb" <<'RUBY'
module TitleHelper
  def title_for( page )
    page.to_s
  end
end
RUBY

cat > "$FIX/spec/helpers/badge_helper_spec.rb" <<'RUBY'
RSpec.describe BadgeHelper do
  it "badges" do
    badge_for( 1 ) # @helper_by_location
  end
end
RUBY

cat > "$FIX/spec/views/title_helper_spec.rb" <<'RUBY'
RSpec.describe TitleHelper, type: :helper do
  it "titles" do
    title_for( 1 ) # @helper_by_type
  end
end
RUBY

# a shared context's defs reach every group that includes it: no other file's group method, a shared one
cat > "$FIX/spec/support/with_clerk.rb" <<'RUBY'
RSpec.shared_context "with clerk" do
  def clerk_headers
    {}
  end
end
RUBY

# Every name the positive arms reach, defined once more where no example's lookup goes: a Decoy target is a wrong edge.
cat > "$FIX/lib/decoy.rb" <<'RUBY'
class Decoy
  def local_helper; end
  def wire_response; end
  def parsed_body; end
  def reset_clock; end
  def site_name; end
  def cents; end
  def charge; end
  def badge_for( u ); end
  def title_for( p ); end
  def stamp_group( n ); end
  def flag_on; end
  def tag_on; end
  def case_on; end
  def global_tick; end
  def admin_only; end
  def crumb_for( p ); end
  def table_each; end
  def front_row; end
  def local_table; end
  def with_env( h ); end
  def encode_wire; end
  def frame_wire; end
  def wire_table; end
  def sig( a = nil ); end
  def everywhere; end
end
RUBY

# ── review round (PR #1103) ─────────────────────────────────────────────────────────────────────────────────────────
# a reopened Class: at a group's own body self is the group CLASS, which answers Class's (and Module's) methods
cat > "$FIX/lib/class_ext.rb" <<'RUBY'
class Class
  def stamp_group( name )
    name
  end
end
RUBY

for m in Flag:flag_on Tag:tag_on Case:case_on Global:global_tick
do
    lower="$( printf '%s' "${m%%:*}" | tr '[:upper:]' '[:lower:]' )"
    printf 'module %sHelper\n  def %s\n    true\n  end\nend\n' "${m%%:*}" "${m##*:}" > "$FIX/spec/support/${lower}_helper.rb"
done

# a TOP-LEVEL include mixes the module into Object: every example answers it
cat > "$FIX/spec/support/global_mixin.rb" <<'RUBY'
include GlobalHelper
RUBY

# two modules with one final segment: the index knows an owner by that segment (floor f)
cat > "$FIX/spec/support/admin_helpers.rb" <<'RUBY'
module Admin
  module Helpers
    def admin_only
      true
    end
  end
end
RUBY

cat > "$FIX/spec/support/other_helpers.rb" <<'RUBY'
module Other
  module Helpers
    include GadgetKit
    def other_only
      true
    end
  end
end
RUBY
printf 'module GadgetKit\n  def gadget_call\n    true\n  end\nend\n' > "$FIX/lib/gadget_kit.rb"
# a module written by its full path, and a top-level one named like that path's tail (floor f)
printf 'module Suite\n  module Helper\n    module Crate\n      def crate_named\n        true\n      end\n    end\n  end\nend\n' > "$FIX/spec/support/suite_crate.rb"
printf 'module Crate\n  def crate_loose\n    true\n  end\nend\n' > "$FIX/lib/crate.rb"

# a helper spec whose path names `helpers/` twice: the location rule is the spec/helpers/ DIRECTORY, wherever it sits
cat > "$FIX/app/helpers/crumb_helper.rb" <<'RUBY'
module CrumbHelper
  def crumb_for( page )
    page.to_s
  end
end
RUBY

mkdir -p "$FIX/spec/helpers/myspec/helpers"
cat > "$FIX/spec/helpers/myspec/helpers/crumb_helper_spec.rb" <<'RUBY'
RSpec.describe CrumbHelper do
  it "crumbs" do
    crumb_for( 1 ) # @helper_nested_dir
  end
end
RUBY

# a module written bare in the include, and another namespace's of that name (floor f)
printf 'module Tools\n  def use_top\n    true\n  end\nend\n' > "$FIX/spec/support/tools.rb"
printf 'module Shed\n  module Tools\n    def use_shed\n      true\n    end\n  end\nend\n' > "$FIX/spec/support/shed_tools.rb"

REV=spec/requests/review_spec.rb
cat > "$FIX/$REV" <<'RUBY'
RSpec.describe "review" do
  stamp_group :review # @class_body
  include TagHelper unless ENV[ "NO_TAGS" ]
  if ENV[ "CASES" ]
    include CaseHelper
  end
  include Admin::Helpers
  include Suite::Helper::Crate
  include Tools

  FactoryBot.define do
    factory :gadget do
      spin_count { 3 } # @nested_factory
    end
  end

  it "reaches" do
    flag_on # @cond_config_include
    tag_on # @cond_group_include
    case_on # @cond_body_include
    global_tick # @main_include
    admin_only # @qualified_include
    other_only # @other_qualified
    gadget_call # @other_ancestor
    crate_named # @full_path
    crate_loose # @path_tail
    use_top # @bare_include
    use_shed # @bare_namesake
    stamp_group :example # @class_in_example
    ::Class.new( Widget ) do
      spin # @abs_class_new
    end
    Class.new( Widget ) do
      spin # @class_new
    end
  end
end
RUBY

# ── maintainer review (PR #1103, 2026-12-27) ────────────────────────────────────────────────────────────────────────
# 1. `config.include Test::Helper::Formula` in a tree that also has `class Formula`: the same final segment, and a class
# is never mixed in. Nor is a module's own singleton method: `include M` hands over M's instance methods alone.
cat > "$FIX/app/formula.rb" <<'RUBY'
class Formula
  def system( cmd, *args )
    cmd
  end

  def self.service( &block )
    Service.new( &block )
  end
end
RUBY

cat > "$FIX/lib/bundle.rb" <<'RUBY'
module Bundle
  def self.system( cmd, *args )
    cmd
  end
end
RUBY

cat > "$FIX/spec/support/formula_helper.rb" <<'RUBY'
module Test
  module Helper
    module Formula
      def self.module_only
        1
      end

      class << self
        def eigen_only
          1
        end
      end

      def formula( name = "f", &block )
        Class.new( ::Formula, &block )
      end

      def each_twice( &block )
        [ 1, 2 ].each( &block )
      end

      def parsed(&)
        CmdParser.new("x", &)
      end
    end
  end
end
RUBY

# 2. extend and prepend mix a module into the groups too; three spellings are not read (floors g, h, i)
for m in Table:table_each Front:front_row Local:local_table Loop:loop_only Configuration:configuration_only Minispec:minispec_only
do
    lower="$( printf '%s' "${m%%:*}" | tr '[:upper:]' '[:lower:]' )"
    printf 'module %sHelper\n  def %s\n    true\n  end\nend\n' "${m%%:*}" "${m##*:}" > "$FIX/spec/support/${lower}_helper.rb"
done

cat > "$FIX/spec/support/other_spellings.rb" <<'RUBY'
RSpec.configuration.include ConfigurationHelper

class Minitest::Spec
  include MinispecHelper
end
RUBY

# 3. in-tree DSL objects that run a block on themselves
cat > "$FIX/lib/cmd_parser.rb" <<'RUBY'
class CmdParser
  def initialize( cmd, &block )
    instance_eval( &block ) if block
  end

  def switch( name )
    name
  end
end

class SubParser < CmdParser
  def flag( name )
    name
  end
end
RUBY

cat > "$FIX/lib/service.rb" <<'RUBY'
class Service
  def initialize( &block )
    instance_eval( &block ) if block
  end

  def run_type( type )
    type
  end
end
RUBY

cat > "$FIX/lib/steps.rb" <<'RUBY'
class Steps
  def self.build( &block )
    steps = new
    steps.instance_eval( &block )
    steps
  end

  class << self
    def assemble( &block )
      new.instance_eval( &block )
    end

    def batch( &block )
      block.call
    end
  end

  def copy_file( from )
    from
  end
end
RUBY

# controls: a constructor that only yields; a reopened core class, whose `new` yields; an application DSL whose method
# shares a hook's name — no group reaches it, so `before do` stays RSpec's
cat > "$FIX/lib/roster.rb" <<'RUBY'
class Roster
  def initialize
    yield self
  end
end

class Array
  def second_last
    self[ -2 ]
  end
end

class Hookset
  def before( &block )
    instance_eval( &block )
  end
end
RUBY

# the location rule: a constant described anywhere but under spec/helpers/ is mixed into nothing — a module neither
cat > "$FIX/lib/ledger.rb" <<'RUBY'
module Ledger
  def post_entry
    true
  end
end

class Account
  def settle
    true
  end
end
RUBY

cat > "$FIX/spec/models/ledger_spec.rb" <<'RUBY'
RSpec.describe Ledger do
  it "posts" do
    post_entry # @described_module
  end
end
RUBY

cat > "$FIX/spec/models/account_spec.rb" <<'RUBY'
RSpec.describe Account do
  it "settles" do
    settle # @described_class_method
  end
end
RUBY

DSL=spec/requests/dsl_spec.rb
cat > "$FIX/$DSL" <<'RUBY'
RSpec.describe CmdParser do
  extend LocalHelper
  table_each # @config_extend
  local_table # @group_extend

  def service_formula( &block )
    formula( "s" ) do
      service( &block )
    end
  end

  it "calls Kernel" do
    system "git", "init" # @mixed_name_class
    module_only # @mixed_singleton
    eigen_only # @mixed_eigen
    formula # @mixed_helper
    front_row # @config_prepend
    table_each # @extend_in_example
    loop_only # @loop_include
    configuration_only # @configuration_include
    minispec_only # @minispec_include
  end

  it "builds DSL objects" do
    CmdParser.new( "x" ) do
      switch "--a" # @const_new
    end
    SubParser.new( "x" ) do
      switch "--a" # @sub_new
    end
    described_class.new( "x" ) do
      switch "--a" # @described_new
    end
    parsed do
      switch "--a" # @helper_new
    end
    formula do
      service do
        run_type :cron # @helper_dsl
      end
    end
    service_formula do
      run_type :cron # @forwarded_dsl
      model_only_helper # @block_other_group
    end
    Steps.build do
      copy_file "a" # @class_method_dsl
    end
    Steps.assemble do
      copy_file "a" # @eigen_method_dsl
    end
  end

  it "yields" do
    Roster.new do
      charge # @yielding_new
    end
    Array.new( 2 ) do
      charge # @core_new
    end
    Thread.new do
      charge # @thread_new
    end
    each_twice do
      charge # @yielding_helper
    end
    Steps.batch do
      charge # @calling_class_method
    end
  end

  before do
    charge # @hook_namesake
  end
end
RUBY

# ── maintainer review, second pass (PR #1103, 2026-12-27) ───────────────────────────────────────────────────────────
# 1. the ancestors of the MODULE the include names, by constant: never what a class or another module of its last segment
# mixes in. `config.include Test::Helper::Formula` beside `class Formula` and `class Resource::Formula < Resource`.
printf 'module Downloadable\n  def url( val = nil )\n    val\n  end\nend\n' > "$FIX/app/downloadable.rb"
printf 'class Livecheck\n  def url( val = nil )\n    val\n  end\nend\n' > "$FIX/app/livecheck.rb"
cat > "$FIX/app/resource.rb" <<'RUBY'
class Resource
  include Downloadable

  class Formula < Resource
  end
end
RUBY

cat > "$FIX/app/shell.rb" <<'RUBY'
module Shell
  def with_env( hash )
    hash
  end
end

class Formula
  include Shell
end

module Kernel
  def with_env( hash )
    hash
  end
end
RUBY

# an ancestor is the constant the module's own include resolves to, and what a module extends itself with is not handed on;
# a concern's ClassMethods are, and what an ancestor mixes in is too
cat > "$FIX/spec/support/wire_helper.rb" <<'RUBY'
module Wire
  module Codec
    include Wire::Frame

    def encode_wire
      true
    end
  end

  module Frame
    def frame_wire
      true
    end
  end
end

module Radio
  module Codec
    def encode_radio
      true
    end
  end
end

module Tuning
  def tune_only
    true
  end
end

module WireHelper
  extend ActiveSupport::Concern
  extend Tuning
  include Wire::Codec

  module ClassMethods
    def wire_table
      true
    end
  end
end
RUBY

# 2. what a reopened Module or Class includes, every class object answers — a group's body is one — and what a reopened
# Object includes, every object does. An Os::Module is not Module.
cat > "$FIX/lib/roots.rb" <<'RUBY'
module Typed
  module Sig
    def sig( arg = nil, &blk )
    end
  end
end

module EveryObject
  def everywhere
    true
  end
end

module OsOnly
  def os_only
    true
  end
end

class Module
  include Typed::Sig
end

class Object
  include EveryObject
end

module Os
  class Module
    include OsOnly
  end
end
RUBY

ANC=spec/requests/ancestry_spec.rb
cat > "$FIX/$ANC" <<'RUBY'
RSpec.describe "ancestry" do
  include WireHelper
  sig { void } # @module_include
  wire_table # @concern_class_method

  it "reaches" do
    url "x" # @namesake_ancestor
    with_env( {} ) # @namesake_ancestor_kernel
    encode_wire # @ancestor_constant
    frame_wire # @ancestor_of_ancestor
    encode_radio # @ancestor_namesake
    tune_only # @ancestor_extend
    everywhere # @object_include
    os_only # @nested_root_name
    sig { void } # @module_include_in_example
  end
end
RUBY

REQ=spec/requests/widgets_spec.rb
cat > "$FIX/$REQ" <<'RUBY'
require "rails_helper"

RSpec.describe Widget, type: :request do
  let( :widget ) { create( :widget ) } # @let_create

  def local_helper
    1
  end

  before do
    allow( Widget ).to receive( :new ) # @allow
  end

  describe "nested" do # @nested_describe
    it "works" do
      local_helper # @group_def
      wire_response # @included
      parsed_body # @included_ancestor
      reset_clock # @top_def
      site_name # @root
      charge # @foreign
      build( :widget ) # @build
      model_only_helper # @other_group_def
      clerk_headers # @shared_def
    end
  end

  describe "money" do
    include MoneyHelper

    it "counts" do
      cents # @group_include
    end
  end

  it "rebinds self" do
    Widget.new.instance_eval do
      spin # @instance_eval
    end
  end
end

create( :outside ) # @outside_group
RUBY

MODEL=spec/models/widget_spec.rb
cat > "$FIX/$MODEL" <<'RUBY'
RSpec.describe Widget do
  def model_only_helper
    1
  end

  def clerk_headers
    {}
  end

  it "reads the request helper" do
    wire_response # @type_filter
    cents # @other_group_include
  end
end
RUBY

FACT=spec/factories/widgets.rb
cat > "$FIX/$FACT" <<'RUBY'
FactoryBot.define do
  factory :widget do
    spin_count { 2 } # @factory
  end
end
RUBY

echo "=== the map is well-formed ==="
MAP="$DIR/a.xml"
if ! "$BIN" "$FIX" --no-cache >"$MAP" 2>"$DIR/a.err"
then
    no "the default map exited non-zero: $( head -3 "$DIR/a.err" )"
fi
if command -v xmllint >/dev/null 2>&1
then
    if xmllint --noout "$MAP"; then ok "xmllint --noout"; else no "xmllint failed"; fi
fi

# The census (src/pincensus.h): one `C` row per call site the resolver decided or refused, so each arm reads ONE line.
census(){
    if ! "$BIN" "$1" --no-cache --pin-census="$DIR/census.tsv" >/dev/null 2>"$DIR/census.err"
    then
        no "--pin-census on $1 exited non-zero: $( head -3 "$DIR/census.err" )"
        return 2
    fi
    return 0
}
# line FILE MARK — the line number carrying `# @MARK` (empty when the marker is missing)
line(){
    grep -n "# @$2\$" "$FIX/$1" | head -1 | cut -d: -f1
}
# rows FILE LINE CALLEE — "mechanism<TAB>targets" of each CALLEE call the census records on FILE:LINE
rows(){
    awk -F'\t' -v f="$1" -v l="$2" -v c="$3" '$1 == "C" && $9 == l && $7 == c && index( $6, f "::" ) == 1 { print $2 "\t" $8 }' "$DIR/census.tsv"
}
# reaches CALLEE TARGET FILE MARK WHY — the CALLEE call on the marked line resolves to TARGET (an id fragment) ALONE: one
# row, one target, no Decoy
reaches(){
    local n r; n="$( line "$3" "$4" )"
    [ -n "$n" ] || { no "fixture marker @$4 missing in $3"; return; }
    r="$( rows "$3" "$n" "$1" )"
    if [ -n "$r" ] && [ "$( printf '%s\n' "$r" | wc -l )" -eq 1 ] && printf '%s\n' "$r" | grep -qF "$2" \
        && ! printf '%s\n' "$r" | grep -qF "|" && ! printf '%s\n' "$r" | grep -qF "::Decoy::"
    then
        ok "@$4 :$1 → $2 ($5)"
    else
        no "@$4 ($3:$n) :$1 does not reach $2 alone ($5); census: $( printf '%s' "$r" | tr '\t\n' ' ;' )"
    fi
}
# refused CALLEE FILE MARK WHY — the CALLEE call on the marked line is recorded, and refused as external
refused(){
    local n r; n="$( line "$2" "$3" )"
    [ -n "$n" ] || { no "fixture marker @$3 missing in $2"; return; }
    r="$( rows "$2" "$n" "$1" )"
    if [ -n "$r" ] && ! printf '%s\n' "$r" | grep -qv "^external	\$"
    then
        ok "@$3 :$1 refused as external ($4)"
    else
        no "@$3 ($2:$n) :$1 is not refused ($4); census: $( printf '%s' "$r" | tr '\t\n' ' ;' )"
    fi
}

census "$FIX" || exit 1

echo "=== FactoryBot's and RSpec's DSL is no application method ==="
refused create         $REQ let_create      "FactoryBot's create (config.include FactoryBot::Syntax::Methods), not Abacus#create"
refused allow          $REQ allow           "rspec-mocks' allow, not AuditGate's singleton allow"
refused describe       $REQ nested_describe "a nested group is RSpec's describe, not Abacus#describe"
refused build          $REQ build           "FactoryBot's build, not Abacus#build"
refused charge         $REQ foreign         "an in-tree class's method is no method of the example"
refused charge         spec/support/spinning.rb shared "inside a shared group, too"
refused model_only_helper $REQ other_group_def "a def inside ANOTHER file's group is that group's method, not this one's"

echo "=== what an example's lookup does reach ==="
reaches local_helper   "widgets_spec.rb::local_helper#"   $REQ group_def         "a def written in the group: the group's own method"
reaches wire_response  "NetHelper::wire_response#"        $REQ included          "config.include NetHelper mixes it into the groups"
reaches parsed_body    "JsonHelper::parsed_body#"         $REQ included_ancestor "an ancestor of an included module"
reaches reset_clock    "clock.rb::reset_clock#"           $REQ top_def           "a top-level def in spec/support: a method of Object"
reaches reset_clock    "clock.rb::reset_clock#"           spec/rails_helper.rb configure_hook "a hook in RSpec.configure runs on the example"
reaches site_name      "Object::site_name#"               $REQ root              "a reopened Object answers every self"
reaches clerk_headers  "with_clerk.rb::clerk_headers#"    $REQ shared_def        "a shared context's def: include_context brings it into any group"
reaches badge_for      "BadgeHelper::badge_for#"          spec/helpers/badge_helper_spec.rb helper_by_location "a helper spec (spec/helpers/) mixes in the module it describes"
reaches title_for      "TitleHelper::title_for#"          spec/views/title_helper_spec.rb   helper_by_type     "so does one that says type: :helper"
reaches cents          "MoneyHelper::cents#"              $REQ group_include     "include MoneyHelper written in a group"
reaches spin           "Widget::spin#"                    $REQ instance_eval     "instance_eval hands self to the receiver: left as before"

echo "=== review round: includes under a condition, top-level includes, qualified names, self-rebinding spellings ==="
reaches flag_on        "FlagHelper::flag_on#"             $REV cond_config_include "config.include FlagHelper if …: a modifier still includes"
reaches tag_on         "TagHelper::tag_on#"               $REV cond_group_include  "include TagHelper unless …, written in the group"
reaches case_on        "CaseHelper::case_on#"             $REV cond_body_include   "include CaseHelper inside an if's body"
reaches global_tick    "GlobalHelper::global_tick#"       $REV main_include        "a top-level include mixes the module into Object"
reaches admin_only     "admin_helpers.rb::Helpers::admin_only#" $REV qualified_include "include Admin::Helpers: the module of that path"
refused other_only     $REV other_qualified      "and not Other::Helpers, whose last segment is the same"
refused gadget_call    $REV other_ancestor       "nor what Other::Helpers includes: the ancestor walk starts at Admin::Helpers"
reaches crate_named    "Crate::crate_named#"              $REV full_path           "include Suite::Helper::Crate"
reaches use_top        "Tools::use_top#"                 $REV bare_include         "include Tools"
reaches stamp_group    "Class::stamp_group#"              $REV class_body          "at the group's own body self is the group class: Class's method"
reaches spin           "Widget::spin#"                    $REV abs_class_new       "::Class.new's block is the new class's: left as before"
reaches spin           "Widget::spin#"                    $REV class_new           "Class.new's block, the same"
reaches crumb_for      "CrumbHelper::crumb_for#"          spec/helpers/myspec/helpers/crumb_helper_spec.rb helper_nested_dir "spec/helpers/ is matched as a directory, not as the path's last mention of it"

echo "=== maintainer review: a class is never mixed in ==="
refused system         $DSL mixed_name_class "Kernel#system: include Test::Helper::Formula mixes in no class Formula"
reaches formula        "formula_helper.rb::Formula::formula#" $DSL mixed_helper "the module of that name is the one mixed in"
refused module_only    $DSL mixed_singleton  "a mixed-in module's own def self.… is no instance's method"
refused eigen_only     $DSL mixed_eigen      "nor is a def in its class << self"
refused post_entry     spec/models/ledger_spec.rb  described_module       "a module described outside spec/helpers/ is mixed into nothing"
refused settle         spec/models/account_spec.rb described_class_method "nor is a described class"

echo "=== maintainer review: extend and prepend ==="
reaches table_each     "TableHelper::table_each#" $DSL config_extend  "config.extend M: a method of the group class"
reaches local_table    "LocalHelper::local_table#" $DSL group_extend  "extend M written in the group"
reaches front_row      "FrontHelper::front_row#"  $DSL config_prepend "config.prepend M"

echo "=== maintainer review: a block an in-tree object runs on itself ==="
reaches switch         "CmdParser::switch#"       $DSL const_new      "CmdParser.new do: the constructor takes the block"
reaches switch         "CmdParser::switch#"       $DSL sub_new        "SubParser.new do: an inherited constructor"
reaches switch         "CmdParser::switch#"       $DSL described_new  "described_class.new do, the same constructor"
reaches switch         "CmdParser::switch#"       $DSL helper_new     "a helper that hands its block to the constructor"
reaches run_type       "Service::run_type#"       $DSL helper_dsl     "formula do … service do: the helper hands its block to Class.new"
reaches run_type       "Service::run_type#"       $DSL forwarded_dsl  "a helper that hands its block on from inside such a block"
reaches copy_file      "Steps::copy_file#"        $DSL class_method_dsl "Steps.build do: def self.build runs its block on the new object"
reaches copy_file      "Steps::copy_file#"        $DSL eigen_method_dsl "the same in class << self"
refused model_only_helper $DSL block_other_group "whatever object runs the block, another file's group def is not its method"
refused charge         $DSL calling_class_method "a class method that only calls its block"
refused charge         $DSL yielding_new    "a constructor that only yields leaves self the example's"
refused charge         $DSL core_new        "Array.new yields, reopened in the tree or not"
refused charge         $DSL thread_new      "Thread.new yields"
refused charge         $DSL yielding_helper "a helper that hands its block to each"
refused charge         $DSL hook_namesake   "before do is RSpec's: no group reaches Hookset#before"

echo "=== maintainer review, second pass: a mixed-in module's ancestors, by constant ==="
refused url            $ANC namesake_ancestor "include Test::Helper::Formula hands over nothing class Formula or Resource::Formula mixes in"
reaches with_env       "Kernel::with_env#"        $ANC namesake_ancestor_kernel "so Kernel#with_env stands alone, without class Formula's Shell"
reaches encode_wire    "Codec::encode_wire#"      $ANC ancestor_constant "the module's own include, by the constant it resolves to"
reaches frame_wire     "Frame::frame_wire#"       $ANC ancestor_of_ancestor "and that module's"
refused encode_radio   $ANC ancestor_namesake "Radio::Codec is not the Wire::Codec the module includes"
refused tune_only      $ANC ancestor_extend   "what the module extends itself with stays the module's own"
reaches wire_table     "ClassMethods::wire_table#" $ANC concern_class_method "a concern's ClassMethods: the group class's"

echo "=== maintainer review, second pass: what a reopened root includes ==="
reaches sig            "Sig::sig#"                $ANC module_include  "class Module; include Typed::Sig: a group's body is a Module"
reaches everywhere     "EveryObject::everywhere#" $ANC object_include  "class Object; include EveryObject: every example is an Object"
refused os_only        $ANC nested_root_name  "Os::Module is not Module"

echo "=== stated floors ==="
pinned(){
    local n r; n="$( line "$2" "$3" )"
    r="$( rows "$2" "$n" "$1" )"
    printf '%s\n' "$r" | grep -qF "$4" && ok "floor ($5) pinned: @$3 :$1 → $4" \
        || no "floor ($5) moved: @$3 ($2:$n) :$1 no longer binds $4 — flip this arm; census: $( printf '%s' "$r" | tr '\t\n' ' ;' )"
}
pinned create        $REQ   outside_group "Abacus::create#"          "a: a spec file's top level outside every group"
pinned spin_count    $FACT  factory       "Widget::spin_count#"      "b: a FactoryBot.define block is another self"
pinned wire_response $MODEL type_filter   "NetHelper::wire_response#" "c: config.include's type: filter is not read"
pinned spin_count    $REV   nested_factory "Widget::spin_count#"     "b: so is a FactoryBot.define block written inside a group"
pinned cents         $MODEL other_group_include "MoneyHelper::cents#" "d: a group's include counts for every group"
pinned stamp_group   $REV   class_in_example "Class::stamp_group#"   "e: Class's method is kept inside an example too"
pinned use_shed      $REV   bare_namesake "shed_tools.rb::Tools::use_shed#" "f: a module included by its bare name keeps every module's of that name"
pinned crate_loose   $REV   path_tail     "lib/crate.rb::Crate::crate_loose#" "f: and a top-level module named like the written path's tail"
pinned table_each    $DSL   extend_in_example "TableHelper::table_each#" "e: an extended module's method is kept inside an example too"
pinned sig           $ANC   module_include_in_example "Sig::sig#"    "e: what a reopened Module includes is kept inside an example too"
# lost NAME MARK FLOOR — a helper Ruby does run, refused because the spelling that mixes it in is not read
lost(){
    local n r; n="$( line "$DSL" "$2" )"
    r="$( rows "$DSL" "$n" "$1" )"
    [ "$r" = "external	" ] && ok "floor ($3) pinned: @$2 :$1 is refused as external" \
        || no "floor ($3) moved: @$2 ($DSL:$n) :$1 is no longer refused — flip this arm; census: $( printf '%s' "$r" | tr '\t\n' ' ;' )"
}
lost   loop_only          loop_include          "g: [ A, B ].each { |m| config.include m } names no constant"
lost   configuration_only configuration_include "h: RSpec.configuration.include M is not read"
lost   minispec_only      minispec_include      "i: an include in a reopened Minitest::Spec is not a group's"

echo "=== determinism and warm == cold ==="
if ! "$BIN" "$FIX" --no-cache >"$DIR/b.xml" 2>"$DIR/b.err"
then
    no "the second --no-cache run exited non-zero: $( head -3 "$DIR/b.err" )"
fi
cmp -s "$MAP" "$DIR/b.xml" && ok "byte-identical across two --no-cache runs" \
    || no "output differs across runs"
if ! "$BIN" "$FIX" --cache="$DIR/c.bin" >"$DIR/cold.xml" 2>"$DIR/cold.err"
then
    no "the cold cache run exited non-zero: $( head -3 "$DIR/cold.err" )"
fi
if ! "$BIN" "$FIX" --cache="$DIR/c.bin" >"$DIR/warm.xml" 2>"$DIR/warm.err"
then
    no "the warm cache run exited non-zero: $( head -3 "$DIR/warm.err" )"
fi
cmp -s "$DIR/cold.xml" "$DIR/warm.xml" && cmp -s "$MAP" "$DIR/cold.xml" && ok "warm run == cold run == --no-cache run" \
    || no "the cache disagrees with the --no-cache run"

echo
[ "$fail" -eq 0 ] && echo "ALL PASS" || { echo "SOME CHECKS FAILED"; exit 1; }
