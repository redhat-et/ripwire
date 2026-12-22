// RS-MACRO-ITEMS negatives: a `macro_rules!` template, a DSL body, an arm body and a macro inside a function body are not items
// of this crate.
macro_rules! make_template {
    ($name:ident) => {
        fn template_fn() {
            template_callee();
        }
    };
}

pub fn template_callee() {}

// N3: a body that reads as items up to its last line: the items parse runs to the end and fails, so nothing is defined.
some_dsl! {
    fn ghost_dsl() -> u32 { dsl_callee() }
    @dsl_marker => done
}

// N3 premise: the same macro over a body that is items all through defines its fn.
some_dsl! {
    fn ghost_ok() -> u32 { dsl_callee() }
}

pub fn dsl_callee() -> u32 {
    0
}

// N4: a `=>` arm body is an expression, never items: its fn is no definition (premise: its call is still read).
router! {
    GET "/users" => { fn list_users() -> u32 { load_all() } }
    POST "/users" => { struct Payload { body: u32 } }
}

fn load_all() -> u32 {
    0
}

// N5: a macro inside a function body is not at item position: its fn is no definition (premise: its call belongs to the host).
pub fn host() -> u32 {
    cfg_feat! {
        fn not_item_pos() -> u32 { inner_call() }
    }
    0
}

fn inner_call() -> u32 {
    1
}

pub fn neg_driver() {
    template_callee();
}
