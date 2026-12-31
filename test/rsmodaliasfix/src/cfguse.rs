#[cfg(unix)]
use crate::widget as c;
#[cfg(not(unix))]
use crate::deep as c;

pub fn cfgRun() -> u32 {
    c::build()
}
