#[cfg(unix)]
pub use crate::real::build;
#[cfg(not(unix))]
pub use other_crate::build;
