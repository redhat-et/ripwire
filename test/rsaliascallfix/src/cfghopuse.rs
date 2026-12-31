use crate::cfghop::build as make;
use crate::cfghopout::build as craft;

pub fn cfgHopRun() -> u32 {
    make()
}

pub fn cfgHopOutRun() -> u32 {
    craft()
}
