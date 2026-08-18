# OpenPrintTag strategy

## Authority

The baseline is the official
[OpenPrintTag repository at `e0dab1a`](https://github.com/prusa3d/OpenPrintTag/commit/e0dab1ae16838d2c342e7cfc509455441b7d8eba),
inspected 2026-08-17. The format intentionally has no explicit version number:
compatible fields are added under stable integer keys, deprecated keys are not
reused, and an incompatible future format would use another MIME type.

## Format

The current format is NFC-V/ISO15693 memory containing an NDEF TLV. An NDEF
message contains an unchunked MIME record of
`application/vnd.openprinttag`. Its payload contains three CBOR maps:

1. meta at payload offset zero, describing region offsets and sizes;
2. main, for largely static package/material information;
3. optional auxiliary, for dynamic data such as consumed weight and storage.

Each section is at most 512 bytes. Readers must accept non-canonical map order,
skip unknown keys and enum values, and preserve unknown raw CBOR during updates.
The auxiliary region is at least 16 bytes when present and 32 bytes is
recommended. Its position is defined by metadata; readers must not assume it is
after the main region.

NFC-V UIDs are normalized internally to the eight-byte network-order form with
`0xE0` first. Display formatting is separate so library-specific byte order
cannot corrupt UUID derivation.

## Model and codec boundaries

The codec will be host-testable and independent of NFC hardware:

```text
raw tag bytes
  -> Type 5 capability container / TLV parser
  -> NDEF record parser
  -> bounded CBOR parser with raw unknown-field retention
  -> OpenPrintTag normalized model + validation report
```

Encoding produces a proposed byte image and a minimal block-diff plan. It never
writes hardware. The NFC-V layer executes that plan and reports observed bytes;
the provisioner re-parses and semantically verifies them.

The domain model covers identities, GTIN, class/type/name/abbreviation, brand,
dates, nominal and actual weights/lengths, empty container weight, colors,
temperatures and material properties, write protection, consumed weight,
workgroup, storage, user fields, and preserved unknown entries.

## Safe update transaction

1. Inventory one tag and freeze its normalized UID.
2. Read capability container, geometry, required memory, security/write status,
   and all OpenPrintTag regions.
3. Decode and validate bounds before allocating or parsing nested CBOR.
4. Produce an updated representation while retaining unknown fields and bytes.
5. Confirm record/region offsets and sizes are unchanged for a normal update.
6. Compute affected tag blocks and reject protected or out-of-range writes.
7. Write one block at a time with tag-presence and UID checks.
8. Re-read every affected block and compare exact expected bytes.
9. Re-read/decode the logical record and verify the intended field.
10. Report success only after both physical and semantic verification.

Original bytes remain cached through the interaction. A failed verification is
an explicit retryable/non-retryable error and never becomes a successful
inventory operation. Routine backend changes do not continuously rewrite tags.

Initialization/reuse is a distinct operation because it may alter the complete
NDEF structure, protection, AFI/DSFID, and allocation. SLIX2 `PROTECT PAGE` and
password behavior must be implemented only with the exact tag capability and
vendor command documentation.

## Test fixtures

Fixtures will be derived from the official utilities/tests and carry their
upstream revision. Required cases: valid, minimal, optional fields, unknown CBOR,
write-protected, malformed, truncated, unusual geometry, future keys, multiple
NDEF records, non-canonical ordering, tag removal, and block-write mismatch.
