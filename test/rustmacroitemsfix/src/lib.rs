// RS-MACRO-ITEMS fixture (test/rustmacroitemscheck.sh): items written inside brace-delimited macro invocations.
// The cfg_* macros pass their items through unchanged, the way tokio's `cfg_coop! { … }` blocks do.
macro_rules! cfg_feat {
    ($($item:item)*) => { $( #[cfg(feature = "feat")] $item )* }
}

macro_rules! cfg_rt {
    ($($item:item)*) => { $( #[cfg(feature = "rt")] $item )* }
}

macro_rules! cfg_not_feat {
    ($($item:item)*) => { $( #[cfg(not(feature = "feat"))] $item )* }
}

pub mod neg;
pub mod twins;

pub struct Engine;

cfg_feat! {
    /// A function whose only definition is inside a macro block.
    #[inline]
    pub fn poll_proceed(cx: u32) -> u32 {
        register_waker(cx);
        budget_helper()
    }

    pub struct Budget {
        n: u32,
    }

    impl Budget {
        pub fn decrement(&mut self) -> bool {
            check_left(self.n)
        }
    }

    cfg_rt! {
        fn register_waker(cx: u32) {
            wake_inner(cx);
        }
    }

    pub const BUDGET_LIMIT: u32 = 128;
}

impl Engine {
    cfg_rt! {
        pub fn spin(&self) -> u32 {
            poll_proceed(BUDGET_LIMIT)
        }
    }
}

mod inner {
    use super::budget_helper;

    cfg_feat! {
        pub fn deep_item() -> u32 {
            budget_helper()
        }
    }
}

fn budget_helper() -> u32 {
    1
}

fn check_left(n: u32) -> bool {
    n > 0
}

fn wake_inner(_cx: u32) {}

pub fn driver() -> u32 {
    let e = Engine;
    e.spin() + inner::deep_item()
}
