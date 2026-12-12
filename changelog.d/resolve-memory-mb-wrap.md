### Fixed — `RIPWIRE_RESOLVE_MEMORY_MB` of 2^44 MiB or more no longer wraps

`RIPWIRE_RESOLVE_MEMORY_MB` set to 2^44 MiB or more no longer wraps to a zero-byte budget, which forced the resolve pool down to one worker. Such a value is now refused like any other invalid value.
