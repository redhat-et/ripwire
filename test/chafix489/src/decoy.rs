// #489 fixture: a second trait named Cross, so a qualified `impl other::Cross for ...` must name other.rs's, not this one.
pub trait Cross {
    fn cross(&self);
}

pub struct Decoyed;

impl Cross for Decoyed {
    fn cross(&self) {}
}
