// #489 fixture (slice 4d): the `impl Trait for Type` shapes the Rust base read must keep, pinned on main before the fold.
mod other;
mod decoy;

use other::Cross;

pub trait Plain {
    fn act(&self) -> u32;
}

pub trait Greeter {
    fn greet(&self) -> u32 {
        7
    }
    fn tag(&self) -> u32;
}

pub trait Bound {}

pub trait Blanket {
    fn blanket(&self);
}

pub trait Other {}

pub struct Alpha;
pub struct Beta;
pub struct Gamma;
pub struct Delta;
pub struct Wrapper<T>(pub T);
pub struct RefType;
pub struct Lone;

impl Plain for Alpha {
    fn act(&self) -> u32 {
        1
    }
}

impl Plain for Beta {
    fn act(&self) -> u32 {
        2
    }
}

impl<T> Plain for Wrapper<T> {
    fn act(&self) -> u32 {
        3
    }
}

impl<T> Plain for Vec<T> {
    fn act(&self) -> u32 {
        4
    }
}

impl Plain for &RefType {
    fn act(&self) -> u32 {
        5
    }
}

impl Plain for dyn Other {
    fn act(&self) -> u32 {
        6
    }
}

impl<T: Bound> Blanket for T {
    fn blanket(&self) {}
}

impl other::Cross for Alpha {
    fn cross(&self) {}
}

impl Cross for Beta {
    fn cross(&self) {}
}

impl Greeter for Alpha {
    fn tag(&self) -> u32 {
        10
    }
}

impl Greeter for Beta {
    fn greet(&self) -> u32 {
        11
    }
    fn tag(&self) -> u32 {
        12
    }
}

impl Lone {
    fn act(&self) -> u32 {
        0
    }
    fn tag(&self) -> u32 {
        0
    }
}

pub mod nested {
    use super::Plain;

    pub struct Inner;

    impl Plain for Inner {
        fn act(&self) -> u32 {
            20
        }
    }
}

pub fn local_impl() -> u32 {
    struct Local;
    impl Plain for Local {
        fn act(&self) -> u32 {
            30
        }
    }
    Local.act()
}

macro_rules! make_plain {
    ($t:ident) => {
        impl Plain for $t {
            fn act(&self) -> u32 {
                40
            }
        }
    };
}

make_plain!(Delta);

macro_rules! m {
    ($($t:tt)*) => {
        $($t)*
    };
}

m! { impl Plain for Gamma { fn f() { g() } } }

pub fn g() {}

pub fn run_plain(p: &dyn Plain) -> u32 {
    p.act()
}

pub fn run_greet(x: &dyn Greeter) -> u32 {
    x.greet() + x.tag()
}

pub fn run_cross(x: &dyn other::Cross) {
    x.cross()
}

pub fn run_decoy(x: &dyn decoy::Cross) {
    x.cross()
}
