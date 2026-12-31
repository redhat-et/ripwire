use crate::widget as q;

pub fn localModRun() -> u32 {
    mod q {
        pub fn build() -> u32 {
            93
        }
    }
    q::build()
}

pub fn besideLocalRun() -> u32 {
    q::build()
}
