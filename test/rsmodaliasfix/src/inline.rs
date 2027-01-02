use self::kid as k;

mod kid {
    pub fn grow() -> u32 {
        5
    }
}

pub fn inlineRun() -> u32 {
    k::grow()
}
