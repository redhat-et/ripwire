pub mod far {
    pub mod z {
        pub fn distant() -> u32 {
            94
        }
    }
}

pub mod a0 {
    pub use super::far::z::distant;
}

pub mod a1 {
    pub use super::a0::distant;
}

pub mod a2 {
    pub use super::a1::distant;
}

pub mod a3 {
    pub use super::a2::distant;
}

pub mod a4 {
    pub use super::a3::distant;
}

pub mod a5 {
    pub use super::a4::distant;
}

pub mod user {
    use super::a5 as z;

    pub fn farRun() -> u32 {
        z::distant()
    }
}
