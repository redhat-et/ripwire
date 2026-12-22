// RS-MACRO-ITEMS cfg twins (test/rustmacroitemscheck.sh T arms): one name defined once per build is ONE definition, so a call to
// it stays one resolved edge. A plain `#[cfg]` fn beside its `cfg_not_*!` twin, two macro twins, a cfg_if's two arms and a
// labelled variant macro's two arms.
#[cfg(feature = "feat")]
pub fn plain_twin() -> u32 {
    twin_alpha()
}

cfg_not_feat! {
    pub fn plain_twin() -> u32 {
        twin_beta()
    }
}

cfg_feat! {
    pub fn both_twin() -> u32 {
        twin_alpha()
    }
}

cfg_not_feat! {
    pub fn both_twin() -> u32 {
        twin_beta()
    }
}

cfg_if::cfg_if! {
    if #[cfg(unix)] {
        pub fn arm_twin() -> u32 {
            twin_alpha()
        }
    } else {
        pub fn arm_twin() -> u32 {
            twin_beta()
        }
    }
}

cfg_variant! {
    stable: {
        pub fn label_twin() -> u32 {
            twin_alpha()
        }
    },
    unstable: {
        pub fn label_twin() -> u32 {
            twin_beta()
        }
    }
}

fn twin_alpha() -> u32 {
    1
}

fn twin_beta() -> u32 {
    2
}

pub fn twin_driver() -> u32 {
    plain_twin() + both_twin() + arm_twin() + label_twin()
}
