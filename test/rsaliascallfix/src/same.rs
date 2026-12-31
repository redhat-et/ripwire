pub mod plainuse {
    use crate::real::build;

    pub fn sameRun() -> u32 {
        build()
    }
}

pub mod asitself {
    use crate::real::build as build;

    pub fn sameAsRun() -> u32 {
        build()
    }
}
