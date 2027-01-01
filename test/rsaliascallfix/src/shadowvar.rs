use crate::real::build as make;

pub fn localVarRun() -> u32 {
    let make = || 5;
    make()
}

pub fn paramRun(make: fn() -> u32) -> u32 {
    make()
}

pub fn rebindRun() -> u32 {
    let make = make();
    make
}
