#[cfg(unix)]
use crate::real::build as make;
#[cfg(not(unix))]
fn make() -> u32 {
    10
}

pub fn cfgPairRun() -> u32 {
    make()
}
