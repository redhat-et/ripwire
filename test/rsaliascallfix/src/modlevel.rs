pub mod inner {
    use crate::real::build as make;

    pub fn modRun() -> u32 {
        make()
    }
}

pub fn modOuterRun() -> u32 {
    make()
}
