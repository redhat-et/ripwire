// an integration-test target: tests/other.rs is another crate
mod common;

fn it_other_caller() { crate::shared_in_other(); }

fn it_common_caller() { crate::common::common_helper(); }
