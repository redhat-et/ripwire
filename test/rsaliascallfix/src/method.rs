use crate::real::build as make;

pub struct W;

impl W {
    pub fn make(&self) -> u32 {
        11
    }
}

pub fn methodRun(w: W) -> u32 {
    w.make()
}
