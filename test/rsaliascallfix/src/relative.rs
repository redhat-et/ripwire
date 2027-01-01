use super::real::build as make;

pub mod kid {
    pub fn build() -> u32 {
        7
    }
}

pub fn superRun() -> u32 {
    make()
}

pub fn selfRun() -> u32 {
    use self::kid::build as grow;
    grow()
}
