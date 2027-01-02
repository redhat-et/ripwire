pub use crate::widget::build;

pub mod user {
    use crate::facade as f;

    pub fn facadeRun() -> u32 {
        f::build()
    }
}
