#!/usr/bin/env bash
# rubyclassrecvcheck.sh — gate for a Ruby call on a CLASS: `Report.generate`, `User.where( … )`, `Report.new( 1 )`,
# `JSON.parse( s )`. The receiver is a constant, so the call is sent to the class object, and Ruby's lookup on it answers.
# Before this round such a call bound to whichever in-tree method had the name once the class itself missed it: Rails
# apps' `Hash.new`, `Date.new` and `Service.new` all bound to one controller's `new` action, a model's `where` to a mailer
# preview's mock.
# THE RULE (graph.h RubyTypedReceivers::closedLookup; ingest_binds.h classifyRubyReceiver; parser versions 137 and 145):
#   * the class the tree opens at the constant answers from its lookup: the class's singleton methods (`def self.m`, a
#     def or an accessor in `class << self`), what each module it includes defines on its includer (a `def self.m` or an
#     `extend` in a concern's `included do`, a concern's `class_methods do`, a nested `module ClassMethods`), the
#     instance methods of the modules it extends (or includes inside `class << self`), its superclasses' singleton
#     methods, then a reopened Module, Class, Object, Kernel or BasicObject. The shallowest that defines the name
#     decides; what an included module defines on its includer stands at the includer's own level. A class's instance
#     method is its instances' alone, and so is an included module's; a module's own singleton method is the module's.
#     Ruby's order: the class's singleton (with what its included modules define there), then the modules it extends —
#     a `class_methods do` block is one — and only then its superclass's; `extend self` puts a module, and what it
#     includes, on its own class object;
#   * `C.new` is Class#new unless a `def self.new` answers first, and Class#new runs the first `initialize` an instance's
#     lookup finds — never an instance method named `new` (a controller's action);
#   * when nothing there defines the name, Ruby's answer is outside the tree — ActiveRecord::Base's `where`,
#     StandardError's initialize — and the call is refused as external, never bound to an unrelated namesake;
#   * a constant the tree never opens (JSON, Time, RSpec, `Point = Struct.new( … )`) answers only from a reopened root;
#     a QUALIFIED constant names an in-tree class only when the tree opens that path (`Stripe::Customer` is not the
#     app's Customer);
#   * a class written below a base that forwards a class object's call to a new instance — a mailer's
#     (ActionMailer::Base, Devise::Mailer), ActiveSupport::CurrentAttributes — answers a name it lacks from its
#     instances' lookup: `UserMailer.welcome( u )` runs UserMailer#welcome;
#   * a method_missing in a class's lookup answers only what nothing in that lookup defines (Ruby calls it on a miss): such
#     a name is left as before. So is a name a `class << self` delegates (`delegate :reset, to: :instance`), a class
#     method the tree indexes no def of;
#   * the constant is read as Ruby reads it from the call site, by fully-qualified constant (resolve.h's constant index):
#     lexically — the innermost class or module open around the site, its enclosing ones, the top level — then through
#     the ancestors of that open or of a qualified constant's head (`Sub::Failure` for a Failure Sub's superclass nests).
#     The lookup then walks what the class's superclasses and mixins resolve to, so two classes or modules of one name no
#     longer share it (`BankIntegration.process_event` reaches BankIntegration::HookMethods, not MailIntegration's;
#     `Result.new` inside `module Billing`, Billing::Result's initialize). A constant that names nothing the tree opens
#     from the site is outside it (`Row = Struct.new( … )` beside an unrelated in-tree Row);
#   * a namespace Zeitwerk makes of a directory is opened by no file: a constant whose last two segments or more are one
#     the tree opens names it (`Alerts::Senders::Pay` is the tree's `Senders::Pay`).
#
# Stated floors, each pinned below:
#   (a) a constant the tree assigns (`DEFAULT_LIMITS = Limits.new`) is a value of a class the tree does not type: a
#       call on it binds by name as before.
#   (b) LIFTED at parser version 145: the tree tells `include` from `extend`, so an included module's instance method no
#       longer answers a call on the class (`Report.print_me` is refused).
#   (c) a module's every instance method answers a call on the module: `module_function` is not read, so a method a
#       module neither copies with it nor gets from `extend self` answers too. `extend self` is read (parser version 145):
#       with it, what the module includes answers as well.
#   (d) a tree with no Ruby superclass, mixin or constant reference keeps no constant index: there a constant is read by
#       its final segment, a qualified one only where the tree opens that path, and two classes of one name share a lookup.
#   (e) a module mixed in by a call rather than a class-body directive — `Tool.extend( Tool::Ext )`, or
#       `singleton_class.prepend EscapeExt` in the body (activesupport's ERB::Util) — is in no lookup: a call it answers
#       is refused.
#   (f) a class `Struct.new( … ) do … end` or `Data.define( … ) do … end` builds is opened by no file: a def in its block
#       (`def self.from`) answers no call on its constant, which is refused.
#   (g) `class << Clock` opens another object's singleton: its defs read as top-level defs, which no call with a receiver
#       reaches, so `Clock.tick` is refused (activesupport's `class << Benchmark; def ms`).
#   (h) LIFTED at parser version 145: a mixin's own singleton method (`def self.x` in the module's body) stays the
#       module's (`Speaker.shout` is refused, `Shouting.shout` answers), while one written inside a concern's
#       `included do … end` block, which runs on the includer, is the includer's (`Engine.configurations`).
#   (i) LIFTED (parser version 145, a resolver change): a call to self answers from what self is — the class object in a
#       singleton method, an instance in a class's other defs — and a receiver the code builds is an instance:
#       `svc = Service.new( 9 ); svc.call` reaches the instance `call`, not `def self.call`, and a bare `new` in a class
#       method reaches its class's initialize (refused when neither the class nor one below it has one). A name only the
#       other side defines declines: self may be another's in a block. Left as before: an instance method of a module, a
#       def a concern defines for its includers, a class body, a module or a FactoryBot build as a receiver, and what a
#       lookup holding a method_missing misses. The superclass a class writes is never the class itself (`class Creation <
#       Creation` inside `module MySQL`).
#   (j) a method_missing that only an instance answers (an instance method of the class or of a module it includes) still
#       leaves a call on the class object to the name ladder when the lookup misses: `Proxy.anything` binds by name, where
#       Ruby raises NoMethodError.
#   (k) two modules extended at one level answer their union: `Dual.pick` splits between First and Second, where Ruby
#       takes the later `extend`.
#
# Usage:  test/rubyclassrecvcheck.sh   |   RIPWIRE_BIN=asan/ripwire test/rubyclassrecvcheck.sh
# Exits non-zero on any failure. Self-contained via mktemp.
set -u
ROOT="$( cd "$( dirname "$0" )/.." && pwd )"
BIN="${1:-${RIPWIRE_BIN:-$ROOT/build/ripwire}}"
[ "${BIN#/}" = "$BIN" ] && BIN="$ROOT/$BIN"
fail=0
ok(){ echo "  PASS  $1" || { fail=1; echo "  FAIL  could not write the PASS line for: $1"; }; return 0; }
no(){ echo "  FAIL  $1"; fail=1; }

[ -x "$BIN" ] || { echo "no ripwire binary at $BIN — build first (cmake --build build -j)"; exit 2; }
. "$ROOT/test/lib/binlive.sh"; binlive_or_exit "$BIN" rubyclassrecvcheck   # a binary that cannot run fails every arm: stop before them

DIR="$( mktemp -d )" || { echo "cannot create a temporary directory — the fixture has nowhere to go"; exit 2; }
trap 'rm -rf "$DIR"' EXIT
FIX="$DIR/fix"
for d in app/mailers app/models app/services app/services/alerts/senders lib/adapters lib/billing lib/shipping lib/mail_integration lib/bank_integration spec
do
    mkdir -p "$FIX/$d"
done

cat > "$FIX/lib/report.rb" <<'RUBY'
class Report
  extend Finders
  include Searchable
  include Taggable
  include Archivable
  include Printable
  include Strikes

  def self.generate( n )
    n
  end

  def initialize( n )
    @n = n
  end

  def render
    "r"
  end
end
RUBY

cat > "$FIX/lib/child_report.rb" <<'RUBY'
class ChildReport < Report
end
RUBY

cat > "$FIX/lib/finders.rb" <<'RUBY'
module Finders
  def lookup( id )
    id
  end

  def self.finder_own
    1
  end
end
RUBY

cat > "$FIX/lib/searchable.rb" <<'RUBY'
module Searchable
  extend ActiveSupport::Concern

  class_methods do
    def search( q )
      q
    end
  end
end
RUBY

cat > "$FIX/lib/taggable.rb" <<'RUBY'
module Taggable
  def self.included( base )
    base.extend ClassMethods
  end

  module ClassMethods
    def tagged_with( t )
      t
    end
  end
end
RUBY

# ActiveSupport::Concern extends a concern's nested ClassMethods onto every includer without a written `extend`
cat > "$FIX/lib/archivable.rb" <<'RUBY'
module Archivable
  extend ActiveSupport::Concern

  module ClassMethods
    def archived
      []
    end
  end
end
RUBY

# another concern's ClassMethods of the same name, which Report never includes
cat > "$FIX/lib/purgeable.rb" <<'RUBY'
module Purgeable
  extend ActiveSupport::Concern

  module ClassMethods
    def archived
      []
    end
  end
end
RUBY

cat > "$FIX/app/mailers/application_mailer.rb" <<'RUBY'
class ApplicationMailer < ActionMailer::Base
end
RUBY

cat > "$FIX/app/mailers/user_mailer.rb" <<'RUBY'
class UserMailer < ApplicationMailer
  def welcome( u )
    u
  end
end
RUBY

cat > "$FIX/app/models/current.rb" <<'RUBY'
class Current < ActiveSupport::CurrentAttributes
  attribute :user
end
RUBY

cat > "$FIX/app/models/application_record.rb" <<'RUBY'
class ApplicationRecord < ActiveRecord::Base
  self.abstract_class = true
end
RUBY

cat > "$FIX/app/models/user.rb" <<'RUBY'
class User < ApplicationRecord
  def self.admins
    where( admin: true )
  end
end
RUBY

cat > "$FIX/app/models/customer.rb" <<'RUBY'
class Customer < ApplicationRecord
  def self.create_from( params )
    params
  end
end
RUBY

cat > "$FIX/lib/billing/invoice.rb" <<'RUBY'
module Billing
  class Invoice
    def self.issue( n )
      n
    end

    def void
      true
    end
  end
end
RUBY

# a top-level class of the described class's final name: described_class keeps only `Invoice`, which names this one
cat > "$FIX/lib/invoice.rb" <<'RUBY'
class Invoice
  def self.void
    false
  end
end
RUBY

cat > "$FIX/lib/errors.rb" <<'RUBY'
class ValidationFailed < StandardError
end

class Base
  class Failure < StandardError
    def initialize( m )
      super
    end
  end
end

class Sub < Base
end
RUBY

cat > "$FIX/lib/core_ext.rb" <<'RUBY'
class Module
  def cached_name
    name
  end
end

class Time
  def self.zone_now
    now
  end
end
RUBY

cat > "$FIX/lib/limits.rb" <<'RUBY'
class Limits
  def fetch_limit( k )
    k
  end
end

DEFAULT_LIMITS = Limits.new
RUBY

cat > "$FIX/lib/dynamic.rb" <<'RUBY'
class Dynamic
  def self.method_missing( name, *args )
    name
  end
end
RUBY

cat > "$FIX/lib/builder.rb" <<'RUBY'
class Builder
  def self.new( *args )
    super
  end

  def initialize( x )
    @x = x
  end
end
RUBY

# a class method and an instance method of one name, the instance half in a reopening
cat > "$FIX/lib/service.rb" <<'RUBY'
class Service
  def self.call( x )
    new( x ).call
  end
end
RUBY

cat > "$FIX/lib/service_instance.rb" <<'RUBY'
class Service
  def initialize( x )
    @x = x
  end

  def call
    @x
  end
end
RUBY

cat > "$FIX/lib/settings.rb" <<'RUBY'
class Settings
  class << self
    include Defaults
    attr_accessor :config

    def build_all
      []
    end
  end

  attr_reader :label
end
RUBY

# an instance method named new, as a controller's action is
cat > "$FIX/lib/pipeline.rb" <<'RUBY'
class Pipeline
  def initialize( steps )
    @steps = steps
  end

  def new
    "an action named new"
  end
end
RUBY

# a concern with an instance method and a ClassMethods method of one name
cat > "$FIX/lib/strikes.rb" <<'RUBY'
module Strikes
  extend ActiveSupport::Concern

  def strike?
    false
  end

  module ClassMethods
    def strike?
      true
    end
  end
end
RUBY

cat > "$FIX/lib/printable.rb" <<'RUBY'
module Printable
  def print_me
    "p"
  end
end
RUBY

cat > "$FIX/lib/defaults.rb" <<'RUBY'
module Defaults
  def preset_names
    []
  end
end
RUBY

cat > "$FIX/lib/util.rb" <<'RUBY'
module Util
  def helper
    1
  end
end
RUBY

cat > "$FIX/lib/registry.rb" <<'RUBY'
class Registry
  class << self
    delegate :reset, to: :instance

    def instance
      @instance ||= new
    end
  end

  def reset
    true
  end
end
RUBY

# Zeitwerk: app/services/alerts/senders/ is the namespace Alerts::Senders, which no file opens
cat > "$FIX/app/services/alerts/senders/pay.rb" <<'RUBY'
module Alerts
  class Senders::Pay
    def self.done?( x )
      x
    end
  end
end
RUBY

# two modules of one name, each extended by its own integration
for m in Mail Bank
do
    f="$( printf '%s' "$m" | tr 'A-Z' 'a-z' )_integration"
    printf 'module %sIntegration\n  extend HookMethods\nend\n' "$m" > "$FIX/lib/$f.rb"
    printf 'module %sIntegration\n  module HookMethods\n    def process_event( id )\n      id\n    end\n  end\nend\n' "$m" > "$FIX/lib/$f/hook_methods.rb"
done

# two classes of one name; a call inside `module Billing` names Billing's
cat > "$FIX/lib/billing/result.rb" <<'RUBY'
module Billing
  class Result
    def initialize( a )
      @a = a
    end
  end
end
RUBY

cat > "$FIX/lib/shipping/result.rb" <<'RUBY'
module Shipping
  class Result
    def initialize( b )
      @b = b
    end
  end
end
RUBY

cat > "$FIX/lib/billing/charge.rb" <<'RUBY'
module Billing
  class Charge
    def settle
      Result.new( 1 ) # @lexical_new
    end
  end
end
RUBY

# a Struct constant local to a class, beside an unrelated in-tree class of that name
cat > "$FIX/lib/exporter.rb" <<'RUBY'
class Exporter
  Row = Struct.new( :a )

  def run
    Row.new( 1 ) # @struct_local
  end
end
RUBY

cat > "$FIX/lib/reports_row.rb" <<'RUBY'
module Reports
  class Row
    def initialize( x )
      @x = x
    end
  end
end
RUBY

# floor (e): a module extended at run time
cat > "$FIX/lib/tool.rb" <<'RUBY'
module Tool
  module Ext
    def tool_reset
      true
    end
  end
end

Tool.extend( Tool::Ext )
RUBY

# floor (f): a def in a Data.define block
cat > "$FIX/lib/filters.rb" <<'RUBY'
class Selection
  Filters = Data.define( :search ) do
    def self.from( h )
      new( search: h[:search] )
    end
  end

  def build( h )
    Filters.from( h ) # @data_block_floor
  end
end
RUBY

# floor (g): another object's singleton class, opened from outside it
cat > "$FIX/lib/clock_ext.rb" <<'RUBY'
class << Clock
  def tick
    1
  end
end
RUBY

# what a module a class includes defines on the class object: a def self.x in a concern's included block (it runs on the
# includer) and an extend there — but not a module-body def self.x or extend, which stay the module's own
cat > "$FIX/lib/configurable.rb" <<'RUBY'
module Configurable
  extend ActiveSupport::Concern
  extend Tunables

  included do
    extend Knobs

    def self.configurations
      {}
    end
  end

  module ClassMethods
    def configure
      1
    end
  end
end

module Tunables
  def tune
    1
  end
end

module Knobs
  def knob
    1
  end
end

class Engine
  include Configurable
end

module Shouting
  def self.shout
    1
  end
end

class Speaker
  include Shouting
end

# a method_missing answers only what nothing in the lookup defines (ActiveRecord::Base extends DynamicMatchers)
module Matchers
  def method_missing( name, *args )
    super
  end
end

class Store
  extend Matchers
  include Configurable
end

# a concern that includes a concern: the inner one's included block runs on the outer one's includer, whose own
# singleton it then defines — ahead of a module the includer extends
module Outer
  extend ActiveSupport::Concern
  include Configurable
end

module Presets
  def configurations
    {}
  end
end

class Rig
  extend Presets
  include Outer
end

# an extended module's initialize is the class object's method, never what Class#new runs
module Assembly
  def initialize( *args )
    super
  end
end

class Gadget
  extend Assembly
end

# Ruby's order on a class object: the class's own singleton, then the modules it extends (a concern's ClassMethods and
# class_methods block among them), and only then its superclass's
module Ranked
  extend ActiveSupport::Concern

  class_methods do
    def rank
      1
    end

    def tier
      1
    end
  end

  module ClassMethods
    def grade
      1
    end
  end
end

class Listing
  def self.grade
    0
  end
end

class Featured < Listing
  include Ranked

  def self.rank
    0
  end
end

# extend self: a module's own methods, and those of the modules it includes, answer a call on it
module Codec
  def encode( x )
    x
  end
end

module JsonCodec
  include Codec
  extend self
end

# floor (e): a singleton_class.prepend is a call, not a class-body directive
module EscapeExt
  def escape_text( s )
    s
  end
end

module Escaper
  singleton_class.prepend EscapeExt
end

# floor (j): a method_missing only an instance answers
class Proxy
  def method_missing( name, *args )
    super
  end
end

# floor (k): two modules extended at one level
module First
  def pick
    1
  end
end

module Second
  def pick
    2
  end
end

class Dual
  extend First
  extend Second
end
RUBY

# a call to self answers from what self is: the class object in a singleton method, an instance in any other def
cat > "$FIX/lib/job.rb" <<'RUBY'
class Job
  def self.run
    2
  end

  def self.prepare
    0
  end
end
RUBY

# the instance half in a reopening, so each arm names its def by file
cat > "$FIX/lib/job_instance.rb" <<'RUBY'
class Job
  def initialize( x )
    @x = x
  end

  def run
    1
  end

  def perform
    1
  end
end
RUBY

# a class whose initialize is outside the tree, building itself in a class method; its delegation DSL leaves step 2's
# reach open (rubyreachcheck floor (b)), so Builder's def self.new is a class-side namesake in reach
cat > "$FIX/lib/gauge.rb" <<'RUBY'
class Gauge
  include ActiveModel::Model
  delegate :to_s, to: :value

  def self.build( v )
    new( value: v ) # @class_self_new_out_of_tree
  end
end
RUBY

# a class method building self: a subclass's initialize runs when self is the subclass; with none anywhere, Object's
cat > "$FIX/lib/card.rb" <<'RUBY'
class CardPresenter
  def self.present( list )
    list.map { |x| new( x ) } # @class_self_new_cone
  end
end

class WideCardPresenter < CardPresenter
  def initialize( x )
    @x = x
  end
end

class Blank
  def self.make
    new # @class_self_new_no_initialize
  end
end
RUBY

# self has no one side in a module's instance method (ActiveRecord's ConnectionHandling, extended onto Base): its call to
# a class method the includer's concern defines stays where the ladder had it
cat > "$FIX/lib/handling.rb" <<'RUBY'
module Sharding
  extend ActiveSupport::Concern

  included do
    def self.current_shard
      :default
    end
  end
end

module Handling
  def connected?
    current_shard # @module_method_self
  end
end

class Store2
  extend Handling
  include Sharding
end
RUBY

# a singleton method_missing forwards a class's call to an instance (ActiveRecord::Migration): a bare call in a class
# method that the class object's lookup misses is left as before, not declined for its side
cat > "$FIX/lib/migration_like.rb" <<'RUBY'
class Migrator
  class << self
    def method_missing( name, *args )
      new.public_send( name, *args )
    end

    def maintain
      quiet # @singleton_missing_miss
    end
  end

  def quiet
    1
  end
end
RUBY

# no class is its own superclass: `class Creation < Creation` inside `module MySQL` names the outer Creation
cat > "$FIX/lib/adapters/creation.rb" <<'RUBY'
module Adapters
  class Creation
    def column_options( o )
      o
    end
  end
end
RUBY

cat > "$FIX/lib/adapters/mysql_creation.rb" <<'RUBY'
module Adapters
  module MySQL
    class Creation < Creation
      def visit_add( o )
        column_options( o ) # @superclass_of_own_name
      end
    end
  end
end
RUBY

cat > "$FIX/lib/adapters/postgres_creation.rb" <<'RUBY'
module Adapters
  module Postgres
    class Creation < Creation
      def column_options( o )
        super
      end
    end
  end
end
RUBY

# the callers in a third reopening: neither run is this file's own
cat > "$FIX/lib/job_calls.rb" <<'RUBY'
class Job
  def self.perform( x )
    run # @class_self_run
    new( x ) # @class_self_new
  end

  class << self
    def enqueue
      run # @singleton_class_self_run
    end
  end

  def work
    run # @instance_self_run
    self.run # @instance_self_dot_run
    prepare # @instance_self_class_only
  end
end
RUBY

cat > "$FIX/lib/batch.rb" <<'RUBY'
class Batch < Job
  def self.run
    3
  end

  def perform
    run # @inherited_instance_run
  end
end
RUBY

cat > "$FIX/lib/helpers.rb" <<'RUBY'
def format_amount( n )
  n.to_s
end
RUBY

# Every name the fixture's calls might bind to by name alone: a Decoy target is a wrong edge.
cat > "$FIX/lib/decoy.rb" <<'RUBY'
class Decoy
  def where( *a ); end
  def find_by( *a ); end
  def parse( s ); end
  def now; end
  def new( *a ); end
  def create_from( p ); end
  def lookup( id ); end
  def search( q ); end
  def tagged_with( t ); end
  def describe( *a ); end
  def anything; end
  def format_amount( n ); end
  def cached_name; end
  def zone_now; end
  def archived; end
  def render; end
  def label; end
  def welcome( u ); end
  def user=( u ); end
  def done?( x ); end
  def tool_reset; end
  def from( h ); end
  def configurations; end
  def shout; end
  def print_me; end
  def finder_own; end
  def preset_names; end
  def knob; end
  def tune; end
  def find_by_name; end
  def rank; end
  def tier; end
  def grade; end
  def encode( x ); end
  def escape_text( s ); end
  def pick; end
  def prepare; end
  def perform; end
end
RUBY

CALLER=app/services/caller.rb
cat > "$FIX/$CALLER" <<'RUBY'
class Caller
  def run( s )
    Report.generate( 1 ) # @own
    ChildReport.generate( 2 ) # @inherited
    Report.lookup( 3 ) # @extended
    Report.search( "q" ) # @concern
    Report.tagged_with( "t" ) # @class_methods
    Report.archived # @concern_class_methods
    Billing::Invoice.issue( 4 ) # @qualified_opened
    Customer.create_from( {} ) # @customer
    Report.new( 5 ) # @new
    ChildReport.new( 6 ) # @new_inherited
    ValidationFailed.new( "x" ) # @new_out_of_tree
    Point.new( 1, 2 ) # @struct
    User.where( admin: true ) # @ar_where
    User.find_by( id: 1 ) # @ar_find_by
    Stripe::Customer.create_from( {} ) # @qualified_not_opened
    JSON.parse( s ) # @json
    Time.now # @time
    Time.zone_now # @time_reopened
    Report.cached_name # @root_module
    JSON.cached_name # @root_external
    Report.format_amount( 7 ) # @private_top
    Dynamic.anything # @missing
    DEFAULT_LIMITS.fetch_limit( :a ) # @value_floor
    Service.call( 9 ) # @singleton
    Settings.config # @singleton_accessor
    Settings.build_all # @singleton_class
    Settings.label # @instance_accessor
    Report.render # @instance
    Pipeline.new( [] ) # @new_action
    Builder.new( 8 ) # @self_new
    Report.print_me # @include_instance
    Util.helper # @module_floor
    UserMailer.welcome( 10 ) # @mailer
    Current.user = 11 # @current
    Registry.reset # @class_delegate
    Alerts::Senders::Pay.done?( 12 ) # @zeitwerk
    BankIntegration.process_event( 13 ) # @fqn_mixin
    Billing::Result.new( 14 ) # @qualified_new
    Tool.tool_reset # @runtime_extend_floor
    Report.strike? # @concern_precedence
    Clock.tick # @foreign_singleton_floor
    Sub::Failure.new( "m" ) # @ancestor_const
    Engine.configurations # @included_singleton
    Speaker.shout # @module_singleton
    Shouting.shout # @module_own
    Report.finder_own # @extended_own_singleton
    Settings.preset_names # @singleton_include
    Engine.knob # @included_extend
    Engine.tune # @module_extend
    Configurable.tune # @module_extend_own
    Configurable.configurations # @included_on_concern
    Searchable.search # @class_methods_on_concern
    Archivable.archived # @nested_class_methods_on_concern
    Store.configurations # @missing_after_lookup
    Store.find_by_name # @missing_miss
    Rig.configurations # @concern_dependency
    Gadget.new # @new_extended
    Featured.rank # @own_before_class_methods_block
    Featured.tier # @class_methods_block
    Featured.grade # @class_methods_before_superclass
    JsonCodec.encode( 1 ) # @extend_self_include
    Escaper.escape_text( "s" ) # @singleton_prepend_floor
    Proxy.anything # @instance_missing_floor
    Dual.pick # @same_level_floor
    svc = Service.new( 9 )
    svc.call # @built_instance_call
    job = Job.new( 1 )
    job.run # @built_instance_run
    job.perform # @built_instance_perform
  end
end

Point = Struct.new( :x, :y )
RUBY

SPEC=spec/report_spec.rb
cat > "$FIX/$SPEC" <<'RUBY'
RSpec.describe Report do # @rspec_describe
  it "generates" do
    described_class.generate( 1 ) # @described
  end
end

RSpec.describe Billing::Invoice do
  it "issues" do
    described_class.issue( 2 ) # @described_qualified
  end
end

RSpec.describe Billing::Invoice do
  subject( :invoice ) { described_class.new }

  it "voids" do
    invoice.void # @described_new_namesake
  end
end

RSpec.describe Billing do
  it "issues through the namespace" do
    described_class::Invoice.issue( 3 ) # @described_path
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
# reaches CALLEE SYM FILE MARK WHY — the CALLEE call on the marked line resolves to SYM, and to no Decoy
reaches(){
    local n r; n="$( line "$3" "$4" )"
    [ -n "$n" ] || { no "fixture marker @$4 missing in $3"; return; }
    r="$( rows "$3" "$n" "$1" )"
    if printf '%s\n' "$r" | grep -qF "::$2#" && ! printf '%s\n' "$r" | grep -qF "::Decoy::"
    then
        ok "@$4 :$1 → $2 ($5)"
    else
        no "@$4 ($3:$n) :$1 does not reach $2 alone ($5); census: $( printf '%s' "$r" | tr '\t\n' ' ;' )"
    fi
}
# only CALLEE SYM FILE MARK WHY — the CALLEE call on the marked line has one target, SYM (a trailing id path, or a whole
# `file::id` one)
only(){
    local n r t; n="$( line "$3" "$4" )"
    [ -n "$n" ] || { no "fixture marker @$4 missing in $3"; return; }
    r="$( rows "$3" "$n" "$1" )"
    t="$( printf '%s\n' "$r" | cut -f2 | tr '|' '\n' | grep . | sed 's/#[0-9]*$//' )"
    if [ "$( printf '%s\n' "$t" | grep -c . )" -eq 1 ] && { [ "$t" = "$2" ] || [ "${t%::$2}" != "$t" ]; }
    then
        ok "@$4 :$1 → $2 alone ($5)"
    else
        no "@$4 ($3:$n) :$1 does not reach $2 alone ($5); census: $( printf '%s' "$r" | tr '\t\n' ' ;' )"
    fi
}
# refused CALLEE FILE MARK WHY — the CALLEE call on the marked line is recorded and refused as external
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

echo "=== the class the tree opens answers: its methods, its mixins', its superclasses' ==="
only    generate      Report::generate        $CALLER own              "the class's own def self.generate"
only    generate      Report::generate        $CALLER inherited        "a superclass's class method"
only    lookup        Finders::lookup         $CALLER extended         "a module the class extends"
only    search        Searchable::search      $CALLER concern          "a concern's class_methods block"
only    tagged_with   ClassMethods::tagged_with $CALLER class_methods  "a nested module ClassMethods the concern extends onto its includer"
only    strike?       ClassMethods::strike?   $CALLER concern_precedence "a concern's ClassMethods, not its instance method of the name"
only    archived      lib/archivable.rb::ClassMethods::archived $CALLER concern_class_methods "the ClassMethods of the concern Report includes, not another concern's"
only    issue         Invoice::issue          $CALLER qualified_opened "a qualified constant whose path the tree opens"
only    process_event lib/bank_integration/hook_methods.rb::HookMethods::process_event $CALLER fqn_mixin "BankIntegration's own HookMethods, not MailIntegration's of that name"
only    new           lib/billing/result.rb::Result::initialize lib/billing/charge.rb lexical_new "Result inside module Billing is Billing::Result, not Shipping's"
only    new           lib/billing/result.rb::Result::initialize $CALLER qualified_new "Billing::Result, from outside the namespace"
only    done?         Pay::done?              $CALLER zeitwerk         "Alerts::Senders::Pay ends in Senders::Pay, a path the tree opens"
only    create_from   Customer::create_from   $CALLER customer         "the app's own Customer"
only    generate      Report::generate        $SPEC   described        "described_class is the group's class"
only    issue         Invoice::issue          $SPEC   described_qualified "a qualified described class is read whole"
only    issue         Invoice::issue          $SPEC   described_path   "described_class::Invoice is Billing::Invoice"

echo "=== a class's instance method is its instances' alone ==="
only    call          lib/service.rb::Service::call $CALLER singleton  "def self.call, not the instance call a reopening defines"
only    config        Settings::config        $CALLER singleton_accessor "an accessor class << self declares"
only    build_all     Settings::build_all     $CALLER singleton_class  "a def in class << self"
refused label         $CALLER instance_accessor "an instance attr_reader is no method of the class object"
refused render        $CALLER instance          "Report#render is Report's instances'"

echo "=== include is the instances' side, extend the class object's (floors (b) and (h) lifted, parser version 145) ==="
refused print_me      $CALLER include_instance  "an included module's instance method is the instances', not the class object's"
refused shout         $CALLER module_singleton  "Shouting's module-body def self.shout stays Shouting's: Speaker.shout raises NoMethodError"
only    shout         Shouting::shout         $CALLER module_own       "a module-body def self.shout answers a call on the module"
refused finder_own    $CALLER extended_own_singleton "an extended module's own def self.x is not among the instance methods extend adds"
only    preset_names  Defaults::preset_names  $CALLER singleton_include "an include inside class << self extends the class object"
only    configurations Configurable::configurations $CALLER included_singleton "a def self.x in a concern's included block runs on the includer"
only    knob          Knobs::knob             $CALLER included_extend  "an extend in a concern's included block extends the includer"
refused tune          $CALLER module_extend     "a concern's body-level extend is the concern's own, not its includer's"
only    tune          Tunables::tune          $CALLER module_extend_own "a module's body-level extend answers a call on the module"
refused configurations $CALLER included_on_concern "an included block runs on each includer, never on the concern"
refused search        $CALLER class_methods_on_concern "a class_methods block extends each includer, never the concern"
refused archived      $CALLER nested_class_methods_on_concern "a nested module ClassMethods extends each includer, never the concern"
only    configurations Configurable::configurations $CALLER concern_dependency "an inner concern's included block runs on the outer one's includer, ahead of a module it extends"
refused new           $CALLER new_extended      "an extended module's initialize is no instance's: Class#new never runs it"
only    rank          Featured::rank          $CALLER own_before_class_methods_block "the class's own def self.rank answers before a class_methods block, which is extended"
only    tier          Ranked::tier            $CALLER class_methods_block "a class_methods block answers its includer"
only    grade         ClassMethods::grade     $CALLER class_methods_before_superclass "an extended module answers before the superclass's singleton"
only    encode        Codec::encode           $CALLER extend_self_include "extend self: what the module includes answers a call on it"

echo "=== a call to self, or on a built instance, answers from its own side (floor (i) lifted, parser version 145) ==="
JOB=lib/job.rb; JOBI=lib/job_instance.rb; JOBC=lib/job_calls.rb
only    run           $JOB::Job::run          $JOBC   class_self_run   "a bare call in def self.perform is the class object's: def self.run"
only    new           Job::initialize         $JOBC   class_self_new   "a bare new in a singleton method is Class#new: it runs initialize"
only    run           $JOB::Job::run          $JOBC   singleton_class_self_run "a def in class << self is the class object's too"
GAUGEN="$( line lib/gauge.rb class_self_new_out_of_tree )"
GAUGE="$( rows lib/gauge.rb "$GAUGEN" new )"
if [ -z "$GAUGEN" ]
then
    no "fixture marker @class_self_new_out_of_tree missing in lib/gauge.rb"
elif ! printf '%s\n' "$GAUGE" | grep -q "::new#"
then
    ok "@class_self_new_out_of_tree :new binds no class's def self.new by name: Class#new runs an initialize"
else
    no "@class_self_new_out_of_tree :new binds a def self.new by name; census: $( printf '%s' "$GAUGE" | tr '\t\n' ' ;' )"
fi
refused new           lib/card.rb class_self_new_no_initialize "a bare new with no initialize in the class or below it runs Object's: outside the tree"
CARDN="$( line lib/card.rb class_self_new_cone )"
CARD="$( rows lib/card.rb "$CARDN" new )"
if [ -n "$CARDN" ] && ! printf '%s\n' "$CARD" | grep -q "^external"
then
    ok "@class_self_new_cone :new is not refused: self may be a class below, whose initialize runs"
else
    no "@class_self_new_cone :new is refused, or its marker is missing; census: $( printf '%s' "$CARD" | tr '\t\n' ' ;' )"
fi
only    run           $JOBI::Job::run         $JOBC   instance_self_run "a bare call in an instance method is the instance's: def run"
only    run           $JOBI::Job::run         $JOBC   instance_self_dot_run "self.run in an instance method is the instance's"
PREPN="$( line $JOBC instance_self_class_only )"
PREP="$( rows $JOBC "$PREPN" prepare )"
if [ -z "$PREPN" ]
then
    no "fixture marker @instance_self_class_only missing in $JOBC"
elif ! printf '%s\n' "$PREP" | grep -q "::Job::prepare#"
then
    ok "@instance_self_class_only :prepare reaches no def self.prepare: an instance answers none (declined, not refused: self may be another's in a block)"
else
    no "@instance_self_class_only :prepare reaches def self.prepare from an instance method; census: $( printf '%s' "$PREP" | tr '\t\n' ' ;' )"
fi
only    run           $JOBI::Job::run         lib/batch.rb inherited_instance_run "Batch's def self.run hides nothing from an instance: Job#run answers"
only    call          lib/service_instance.rb::Service::call $CALLER built_instance_call "svc = Service.new: the instance call, not def self.call"
only    run           $JOBI::Job::run         $CALLER built_instance_run "a built Job is an instance: def run"
only    perform       $JOBI::Job::perform     $CALLER built_instance_perform "a built Job is an instance: def perform, not def self.perform (job_calls.rb)"

only    current_shard Sharding::current_shard lib/handling.rb module_method_self "a module's instance method has no one self: its call keeps the includer's class method"
only    quiet         Migrator::quiet         lib/migration_like.rb singleton_missing_miss "a singleton method_missing may forward a miss to an instance: left as before"
only    column_options lib/adapters/creation.rb::Creation::column_options lib/adapters/mysql_creation.rb superclass_of_own_name "class Creation < Creation in module MySQL names the outer Creation, not the sibling Postgres one"
only    void          lib/billing/invoice.rb::Invoice::void $SPEC described_new_namesake "described_class.new is a Billing::Invoice, not the top-level Invoice's def self.void"

echo "=== a base that forwards to an instance: the instances' lookup answers ==="
only    welcome       UserMailer::welcome     $CALLER mailer           "ActionMailer::Base's class object runs the instance method"
only    user=         Current::user=          $CALLER current          "ActiveSupport::CurrentAttributes forwards to the instance"

echo "=== C.new runs initialize ==="
only    new           Report::initialize      $CALLER new              "Report.new reaches Report#initialize, never a method named new"
only    new           Report::initialize      $CALLER new_inherited    "a subclass with no initialize reaches its superclass's"
refused new           $CALLER new_out_of_tree "StandardError's initialize is outside the tree"
refused new           $CALLER struct          "Point = Struct.new: the tree never opens Point"
refused new           lib/exporter.rb struct_local "Exporter::Row is a Struct: Reports::Row is no constant Exporter names"
only    new           Pipeline::initialize    $CALLER new_action       "an instance method named new (a controller's action) is no Class#new"
only    new           Builder::new            $CALLER self_new         "a def self.new answers first"

echo "=== a lookup that leaves the tree is refused, never handed to a namesake ==="
refused where         $CALLER ar_where        "User.where is ActiveRecord::Base's"
refused find_by       $CALLER ar_find_by      "User.find_by is ActiveRecord::Base's"
refused create_from   $CALLER qualified_not_opened "Stripe::Customer is not the app's Customer: the tree never opens that path"
refused parse         $CALLER json            "JSON is never opened"
refused now           $CALLER time            "Time is opened, and its opening defines no now"
only    zone_now      Time::zone_now          $CALLER time_reopened    "a class the tree reopens answers from the reopening"
refused describe      $SPEC   rspec_describe  "RSpec is never opened"
refused format_amount $CALLER private_top     "a top-level def is a private method of Object: no receiver may call it"

echo "=== a reopened root answers every class object ==="
only    cached_name   Module::cached_name     $CALLER root_module      "a class is a Module"
only    cached_name   Module::cached_name     $CALLER root_external    "so is a class the tree never opens"

echo "=== a class << self delegation answers the name, and a method_missing what the lookup lacks: left as before ==="
DELEG="$( rows $CALLER "$( line $CALLER class_delegate )" reset )"
if printf '%s\n' "$DELEG" | grep -qF "::Registry::reset#"
then
    ok "@class_delegate :reset binds by name as before (a class << self delegates it)"
else
    no "@class_delegate :reset no longer binds by name; census: $( printf '%s' "$DELEG" | tr '\t\n' ' ;' )"
fi
MISSING="$( rows $CALLER "$( line $CALLER missing )" anything )"
if printf '%s\n' "$MISSING" | grep -qF "::Decoy::anything#"
then
    ok "@missing :anything binds by name as before (Dynamic answers any name)"
else
    no "@missing :anything no longer binds by name; census: $( printf '%s' "$MISSING" | tr '\t\n' ' ;' )"
fi
MISS="$( rows $CALLER "$( line $CALLER missing_miss )" find_by_name )"
if printf '%s\n' "$MISS" | grep -qF "::Decoy::find_by_name#"
then
    ok "@missing_miss :find_by_name binds by name as before (nothing in Store's lookup defines it, so Matchers' method_missing may)"
else
    no "@missing_miss :find_by_name no longer binds by name; census: $( printf '%s' "$MISS" | tr '\t\n' ' ;' )"
fi
only    configurations Configurable::configurations $CALLER missing_after_lookup "a def in the lookup answers before any method_missing does: Ruby calls it only on a miss"

echo "=== stated floors ==="
only    fetch_limit   Limits::fetch_limit     $CALLER value_floor      "floor (a): a constant the tree assigns binds by name"
refused tool_reset    $CALLER runtime_extend_floor "floor (e): Tool.extend( Tool::Ext ) at run time is in no lookup"
refused escape_text   $CALLER singleton_prepend_floor "floor (e): singleton_class.prepend EscapeExt is a call, in no lookup"
refused from          lib/filters.rb data_block_floor "floor (f): Filters = Data.define do … end is opened by no file"
refused tick          $CALLER foreign_singleton_floor "floor (g): class << Clock is no open of Clock"
only    helper        Util::helper            $CALLER module_floor     "floor (c): a module's method answers a call on the module"
PROXY="$( rows $CALLER "$( line $CALLER instance_missing_floor )" anything )"
if printf '%s\n' "$PROXY" | grep -qF "::Decoy::anything#"
then
    ok "floor (j) pinned: Proxy.anything binds by name, though only Proxy's instances answer any name"
else
    no "floor (j): Proxy.anything no longer binds by name; census: $( printf '%s' "$PROXY" | tr '\t\n' ' ;' )"
fi
DUAL="$( rows $CALLER "$( line $CALLER same_level_floor )" pick )"
if printf '%s\n' "$DUAL" | grep -qF "::First::pick#" && printf '%s\n' "$DUAL" | grep -qF "::Second::pick#" && ! printf '%s\n' "$DUAL" | grep -qF "::Decoy::"
then
    ok "floor (k) pinned: Dual.pick splits between the two modules Dual extends"
else
    no "floor (k): Dual.pick no longer splits between First and Second; census: $( printf '%s' "$DUAL" | tr '\t\n' ' ;' )"
fi
only    new           Failure::initialize     $CALLER ancestor_const   "Sub::Failure is Base::Failure, through Sub's superclass"

# floor (d): a tree with no superclass, mixin or constant reference keeps no constant index
FIX2="$DIR/noindex"; mkdir -p "$FIX2"
printf 'module Alpha\n  class Row\n    def initialize( a )\n      @a = a\n    end\n  end\nend\n' > "$FIX2/alpha.rb"
printf 'module Beta\n  class Row\n    def initialize( b )\n      @b = b\n    end\n  end\nend\n' > "$FIX2/beta.rb"
printf 'class Caller\n  def run\n    Alpha::Row.new( 1 )\n  end\nend\n' > "$FIX2/caller.rb"
if "$BIN" "$FIX2" --no-cache --pin-census="$DIR/noindex.tsv" >/dev/null 2>&1
then
    NOIX="$( awk -F'\t' '$1 == "C" && $7 == "new" && index( $6, "caller.rb::" ) == 1 { print $8 }' "$DIR/noindex.tsv" )"
    if printf '%s' "$NOIX" | grep -qF "alpha.rb::Row::initialize#" && printf '%s' "$NOIX" | grep -qF "beta.rb::Row::initialize#"
    then
        ok "floor (d) pinned: with no constant index, Alpha::Row.new splits over both Rows' initialize"
    else
        no "floor (d): with no constant index, Alpha::Row.new no longer splits over both Rows; census: $NOIX"
    fi
else
    no "--pin-census on the no-index fixture exited non-zero"
fi

echo "=== determinism and warm == cold ==="
"$BIN" "$FIX" --no-cache >"$DIR/b.xml" 2>/dev/null
if cmp -s "$MAP" "$DIR/b.xml"
then
    ok "byte-identical across two --no-cache runs"
else
    no "output differs across runs"
fi
if ! "$BIN" "$FIX" --cache="$DIR/c.bin" >"$DIR/cold.xml" 2>"$DIR/cold.err"
then
    no "the cold cache run exited non-zero: $( head -3 "$DIR/cold.err" )"
fi
if ! "$BIN" "$FIX" --cache="$DIR/c.bin" >"$DIR/warm.xml" 2>"$DIR/warm.err"
then
    no "the warm cache run exited non-zero: $( head -3 "$DIR/warm.err" )"
fi
[ -s "$DIR/cold.xml" ] || no "zero-evidence premise (rubyclassrecvcheck.sh:1305): the file the next arm judges is empty, so its verdict proves nothing"
if cmp -s "$DIR/cold.xml" "$DIR/warm.xml"
then
    ok "warm run == cold run"
else
    no "the warm cache disagrees with the cold run"
fi

echo "=== --callers: Report.new is a caller of Report#initialize ==="
"$BIN" "$FIX" --no-cache --callers=Report::initialize >"$DIR/callers.xml" 2>/dev/null
if grep -q 'caller.rb' "$DIR/callers.xml"
then
    ok "--callers=Report::initialize names app/services/caller.rb"
else
    no "--callers=Report::initialize does not name the caller: $( head -c 400 "$DIR/callers.xml" )"
fi

echo
[ "$fail" -eq 0 ] && echo "ALL PASS" || { echo "SOME CHECKS FAILED"; exit 1; }
