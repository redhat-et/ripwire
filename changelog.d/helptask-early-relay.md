### Fixed — `--help-task --deadline-ms`: an in-time answer no longer waits for the warm snapshot

`--help-task --deadline-ms`: an answer that is ready by the deadline is now relayed as soon as it is written, and no longer waits for the warm snapshot to be finalized (up to ~170 ms measured on vllm-omni after an edit). Before, an answer that was ready in time could still turn into an abstention.
