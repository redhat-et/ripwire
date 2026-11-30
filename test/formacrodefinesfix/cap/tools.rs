// Twelve top-level items against a cap of 8: eight names and defines_more="4".
macro_rules! tools {
    () => {
        pub const SLOT_00: usize = 0;
        pub const SLOT_01: usize = 1;
        pub const SLOT_02: usize = 2;
        pub const SLOT_03: usize = 3;
        pub const SLOT_04: usize = 4;
        pub const SLOT_05: usize = 5;
        pub const SLOT_06: usize = 6;
        pub const SLOT_07: usize = 7;
        pub const SLOT_08: usize = 8;
        pub const SLOT_09: usize = 9;
        pub const SLOT_10: usize = 10;
        pub const SLOT_11: usize = 11;
    };
}

tools!();

pub fn load_tools() -> usize {
    SLOT_00 + SLOT_11
}
