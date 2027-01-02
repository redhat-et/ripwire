use crate::stranger::w;
use crate::widget;
use crate::deep as deep;

pub fn sameRun() -> u32 {
    widget::build()
}

pub fn sameAsRun() -> u32 {
    deep::build()
}

pub fn ownNameRun() -> u32 {
    w::build()
}
