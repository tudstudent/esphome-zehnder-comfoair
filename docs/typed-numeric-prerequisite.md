# Exact unsigned 64-bit PDO prerequisite

Selector 4 is UINT64, with exactly eight little-endian bytes. The existing
optional PDO 230 path now uses the shared declared-type decoder; its formatter
accepts an exact integer rather than decoding bytes a second time. No float is
used for the bitmask. Existing supported selectors and control paths are unchanged.
Malformed widths leave output unchanged. The existing store accepts this exact
unsigned representation without a representation framework or RMI fields.
