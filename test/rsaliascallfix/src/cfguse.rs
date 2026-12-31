#[cfg(unix)]
use crate::real::build as make;
#[cfg(not(unix))]
use crate::deep::build as make;

pub fn cfgUseRun() -> u32 {
    make()
}
