pub fn make() -> u32 {
    8
}

pub fn innerUseRun() -> u32 {
    use crate::real::build as make;
    make()
}
