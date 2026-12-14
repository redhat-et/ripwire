// #489 fixture: a trait defined in another file than its implementors (lib.rs writes `impl other::Cross for Alpha` and,
// through `use other::Cross`, `impl Cross for Beta`); Remote implements it here.
pub trait Cross {
    fn cross(&self);
}

pub struct Remote;

impl Cross for Remote {
    fn cross(&self) {}
}
