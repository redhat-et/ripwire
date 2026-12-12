// Twelve distinct items past a cap of 8 in the first arm, and a second arm that mints EXTRA_A again and SLOT_11 for the
// first time: defines_more= counts DISTINCT names, so it is 5 (SLOT_08..SLOT_10, EXTRA_A, SLOT_11), not 6.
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
        pub const EXTRA_A: usize = 99;
    };
    (again) => {
        pub const SLOT_11: usize = 11;
        pub const EXTRA_A: usize = 99;
    };
}

tools!();

pub fn load_tools() -> usize {
    SLOT_00 + EXTRA_A
}
