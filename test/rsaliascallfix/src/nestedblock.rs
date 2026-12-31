pub fn make() -> u32 {
    6
}

pub fn afterBlockRun() -> u32 {
    {
        use crate::real::build as make;
    }
    make()
}

pub fn inBlockRun() -> u32 {
    {
        use crate::real::build as make;
        make()
    }
}

pub fn twoBlocksRun(first: bool) -> u32 {
    if first {
        use crate::real::build as make;
        make()
    } else {
        use crate::real::other as make;
        make()
    }
}
