; ripwire SystemVerilog/Verilog tags — written for ripwire (.sv/.svh/.v/.vh), against gmlarumbe/tree-sitter-systemverilog
; v0.5.0's node types (IEEE 1800-2023; Verilog-2005 parses as its subset). OPTIONAL: embedded and used only in a build
; configured with -DRIPWIRE_GRAMMAR_SYSTEMVERILOG=ON. Gate: test/svcheck.sh.
;
; Captured definitions: module, interface, program and class (t="cls"), interface class (t="iface"), package (a module-kind
; symbol), function and task (t="fn"; a task is a function that may consume time). The definition node is the whole
; construct, so --expand prints the body. Scope is the enclosing class/package/module/interface/program, or the class of an
; out-of-body `function void Cls::m();` (ingest_names.h svEnclosingScopeOf): `my_pkg::add1`, `Base::run`.
;
; Captured bases: a class's `extends` base (an inherit reference, derived -> base), so `super.m()` binds along the
; enclosing class's extends chain and nowhere else.
;
; Captured references: a tf call's subroutine name (`f(x)`, `pkg::f(x)`, the last name of `obj.f(x)`), a method call's name
; (`obj.m()`, the `pkg::f()` form this grammar parses as a method call), and the module / interface / program TYPE of an
; instantiation (`leaf u_leaf (...)` is an edge from the enclosing module to `leaf`). Every edge binds by name, as in other
; languages.
;
; NOT captured, a disclosed STEP 1 floor: `implements` lists, class constructors (`function new()`, no name node), extern prototypes
; (`extern function`, `pure virtual`), DPI imports/exports, checker/UDP/primitive instantiations, `bind` (its instantiation
; matches the patterns below but is dropped at capture: ingest_names.h instantiationIsBindDirective), parameters, nets,
; variables, typedefs, enum members, covergroups, properties/sequences, generate-block labels, system tasks ($display), and
; macros (`define/`MACRO). `import pkg::*;` and `include are not file edges (DepDialect::None), so coupling verbs say
; no_file_edges=. Escaped identifiers (\a+b ) are not captured.

; ---- definitions ----
(module_declaration (module_ansi_header name: (simple_identifier) @name)) @definition.class
(module_declaration (module_nonansi_header name: (simple_identifier) @name)) @definition.class
(module_declaration name: (simple_identifier) @name) @definition.class

(interface_declaration (interface_ansi_header name: (simple_identifier) @name)) @definition.class
(interface_declaration (interface_nonansi_header name: (simple_identifier) @name)) @definition.class
(interface_declaration name: (simple_identifier) @name) @definition.class

(program_declaration (program_ansi_header name: (simple_identifier) @name)) @definition.class
(program_declaration (program_nonansi_header name: (simple_identifier) @name)) @definition.class
(program_declaration name: (simple_identifier) @name) @definition.class

(package_declaration name: (simple_identifier) @name) @definition.module

(class_declaration name: (simple_identifier) @name) @definition.class

(interface_class_declaration name: (simple_identifier) @name) @definition.interface

; A class's `extends` base (IEEE 1800 §8.13) as a @reference.base capture (LangFacts::basesAsCaptures): the base's name is the
; LAST simple_identifier of the class_type (`extends Base`, `extends pkg::Base`, `extends Outer #(T)::Inner`), before any
; `#(...)` parameter list written after it (`extends uvm_driver #(my_item)`). The class_type is a child of the class
; declaration, so the derived side is the class (emitBaseRef's `self`). `super.m()` walks these bases (ingest_binds.h
; svSuperMethodCall). `implements` lists (interface_class_type) are not read.
(class_declaration (class_type (simple_identifier) @name .) @reference.base)
(class_declaration (class_type (simple_identifier) @name . (parameter_value_assignment) .) @reference.base)

(function_declaration (function_body_declaration name: (simple_identifier) @name)) @definition.function

(task_declaration (task_body_declaration name: (simple_identifier) @name)) @definition.function

; ---- references ----
(tf_call (simple_identifier) @name) @reference.call

(tf_call (hierarchical_identifier (simple_identifier) @name .)) @reference.call

(method_call_body name: (simple_identifier) @name) @reference.call

(module_instantiation instance_type: (simple_identifier) @name) @reference.call

(interface_instantiation instance_type: (simple_identifier) @name) @reference.call

(program_instantiation instance_type: (simple_identifier) @name) @reference.call
