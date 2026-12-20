// Review 1080 (CodeRabbit on the RS-MACRO-ITEMS port): three shapes the items re-read got wrong.

// R1: a block written at item position is a statement, not items: its fn is no definition (premise: its call is still read).
cfg_feat! { { fn ghost_block() { block_callee(); } } }

pub fn block_callee() {}

// R2: a labelled `{ … }` group holds items even when the invocation spells no `(` at all.
cfg_variants! { stable: { pub struct OnlyType; } }

// R3: a macro inside a `#[cfg(test)]` module writes test code, as the module's own fn is (--ignore-tests drops both).
#[cfg(test)]
mod tests {
    fn direct_test_helper() {}

    cfg_feat! {
        fn macro_test_helper() {}
    }
}
