// RS-MACRO-ITEMS negatives: a `macro_rules!` template and a DSL body are not items of this crate.
macro_rules! make_template {
    ($name:ident) => {
        fn template_fn() {
            template_callee();
        }
    };
}

pub fn template_callee() {}

some_dsl! {
    fn ghost_dsl => not rust at all
}

pub fn neg_driver() {
    template_callee();
}
