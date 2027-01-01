pub fn blockRun() -> u32 {
    use crate::real::build as make;
    make()
}

pub fn outsideRun() -> u32 {
    make()
}
