#[cfg(unix)]
pub use other_crate::build;
#[cfg(not(unix))]
pub use crate::real::build;
