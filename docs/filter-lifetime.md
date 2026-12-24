# Optional filter lifetime control

Include `packages/filter_lifetime.yml` alongside the normal base/dashboard package.
The Requested Filter Lifetime number writes FILTER `1c/01/03` only when explicitly
set. Its initial 150-day display is a local suggested/requested value, not device
readback, and is never sent on boot. Restart does not reapply a setting.

Whole-day values must fit UINT16 (0–65535). This is a wire limit, not a claim that
every ventilation unit accepts that range: consult/verify the unit's allowed range
before changing it. Negative, fractional and non-finite inputs send nothing. The
number publishes a requested value only after local command admission/start, not
after a server acknowledgement. Busy/capacity/type rejection leaves it unchanged.

300 days encodes as `03 1c 01 03 2c 01`. Existing one-byte property writes are
unchanged. The typed command client retains separate outcomes; an empty ACK never
means APPLIED. The local UI budget/display does not establish OEM units, accepted
range or persistence. Separately selected reported ACTUAL and descriptor reads
remain available through the read component, without an implicit confirmation GET.
See [command services](command-services.md) for admission, credit consumption and
custom-caller migration. Host tests do not establish device application.
